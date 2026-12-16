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

export module engrave.score.dom:chord_note;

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

export namespace engrave::score {

// NOTE: keep this in sync with accList array in accidentals.cpp
enum struct AccidentalType : unsigned char {
    ///.\{
    NONE,
    FLAT,
    NATURAL,
    SHARP,
    SHARP2,
    FLAT2,
    SHARP3,
    FLAT3,
    NATURAL_FLAT,
    NATURAL_SHARP,
    SHARP_SHARP,

    // Gould arrow quartertone
    FLAT_ARROW_UP,
    FLAT_ARROW_DOWN,
    NATURAL_ARROW_UP,
    NATURAL_ARROW_DOWN,
    SHARP_ARROW_UP,
    SHARP_ARROW_DOWN,
    SHARP2_ARROW_UP,
    SHARP2_ARROW_DOWN,
    FLAT2_ARROW_UP,
    FLAT2_ARROW_DOWN,
    ARROW_DOWN,
    ARROW_UP,

    // Stein-Zimmermann
    MIRRORED_FLAT,
    MIRRORED_FLAT2,
    SHARP_SLASH,
    SHARP_SLASH4,

    // Arel-Ezgi-Uzdilek (AEU)
    FLAT_SLASH2,
    FLAT_SLASH,
    SHARP_SLASH3,
    SHARP_SLASH2,

    // Extended Helmholtz-Ellis accidentals (just intonation)
    DOUBLE_FLAT_ONE_ARROW_DOWN,
    FLAT_ONE_ARROW_DOWN,
    NATURAL_ONE_ARROW_DOWN,
    SHARP_ONE_ARROW_DOWN,
    DOUBLE_SHARP_ONE_ARROW_DOWN,
    DOUBLE_FLAT_ONE_ARROW_UP,

    FLAT_ONE_ARROW_UP,
    NATURAL_ONE_ARROW_UP,
    SHARP_ONE_ARROW_UP,
    DOUBLE_SHARP_ONE_ARROW_UP,
    DOUBLE_FLAT_TWO_ARROWS_DOWN,
    FLAT_TWO_ARROWS_DOWN,

    NATURAL_TWO_ARROWS_DOWN,
    SHARP_TWO_ARROWS_DOWN,
    DOUBLE_SHARP_TWO_ARROWS_DOWN,
    DOUBLE_FLAT_TWO_ARROWS_UP,
    FLAT_TWO_ARROWS_UP,
    NATURAL_TWO_ARROWS_UP,

    SHARP_TWO_ARROWS_UP,
    DOUBLE_SHARP_TWO_ARROWS_UP,
    DOUBLE_FLAT_THREE_ARROWS_DOWN,
    FLAT_THREE_ARROWS_DOWN,
    NATURAL_THREE_ARROWS_DOWN,
    SHARP_THREE_ARROWS_DOWN,

    DOUBLE_SHARP_THREE_ARROWS_DOWN,
    DOUBLE_FLAT_THREE_ARROWS_UP,
    FLAT_THREE_ARROWS_UP,
    NATURAL_THREE_ARROWS_UP,
    SHARP_THREE_ARROWS_UP,
    DOUBLE_SHARP_THREE_ARROWS_UP,

    LOWER_ONE_SEPTIMAL_COMMA,
    RAISE_ONE_SEPTIMAL_COMMA,
    LOWER_TWO_SEPTIMAL_COMMAS,
    RAISE_TWO_SEPTIMAL_COMMAS,
    LOWER_ONE_UNDECIMAL_QUARTERTONE,
    RAISE_ONE_UNDECIMAL_QUARTERTONE,

    LOWER_ONE_TRIDECIMAL_QUARTERTONE,
    RAISE_ONE_TRIDECIMAL_QUARTERTONE,

    DOUBLE_FLAT_EQUAL_TEMPERED,
    FLAT_EQUAL_TEMPERED,
    NATURAL_EQUAL_TEMPERED,
    SHARP_EQUAL_TEMPERED,
    DOUBLE_SHARP_EQUAL_TEMPERED,
    QUARTER_FLAT_EQUAL_TEMPERED,
    QUARTER_SHARP_EQUAL_TEMPERED,

    FLAT_17,
    SHARP_17,
    FLAT_19,
    SHARP_19,
    FLAT_23,
    SHARP_23,
    FLAT_31,
    SHARP_31,
    FLAT_53,
    SHARP_53,
    EQUALS_ALMOST,
    EQUALS,
    TILDE,

    // Persian
    SORI,
    KORON,

    // Wyschnegradsky
    TEN_TWELFTH_FLAT,
    TEN_TWELFTH_SHARP,
    ELEVEN_TWELFTH_FLAT,
    ELEVEN_TWELFTH_SHARP,
    ONE_TWELFTH_FLAT,
    ONE_TWELFTH_SHARP,
    TWO_TWELFTH_FLAT,
    TWO_TWELFTH_SHARP,
    THREE_TWELFTH_FLAT,
    THREE_TWELFTH_SHARP,
    FOUR_TWELFTH_FLAT,
    FOUR_TWELFTH_SHARP,
    FIVE_TWELFTH_FLAT,
    FIVE_TWELFTH_SHARP,
    SIX_TWELFTH_FLAT,
    SIX_TWELFTH_SHARP,
    SEVEN_TWELFTH_FLAT,
    SEVEN_TWELFTH_SHARP,
    EIGHT_TWELFTH_FLAT,
    EIGHT_TWELFTH_SHARP,
    NINE_TWELFTH_FLAT,
    NINE_TWELFTH_SHARP,

    // (Spartan) Sagittal
    SAGITTAL_5V7KD,
    SAGITTAL_5V7KU,
    SAGITTAL_5CD,
    SAGITTAL_5CU,
    SAGITTAL_7CD,
    SAGITTAL_7CU,
    SAGITTAL_25SDD,
    SAGITTAL_25SDU,
    SAGITTAL_35MDD,
    SAGITTAL_35MDU,
    SAGITTAL_11MDD,
    SAGITTAL_11MDU,
    SAGITTAL_11LDD,
    SAGITTAL_11LDU,
    SAGITTAL_35LDD,
    SAGITTAL_35LDU,
    SAGITTAL_FLAT25SU,
    SAGITTAL_SHARP25SD,
    SAGITTAL_FLAT7CU,
    SAGITTAL_SHARP7CD,
    SAGITTAL_FLAT5CU,
    SAGITTAL_SHARP5CD,
    SAGITTAL_FLAT5V7KU,
    SAGITTAL_SHARP5V7KD,
    SAGITTAL_FLAT,
    SAGITTAL_SHARP,

    // Turkish folk music
    ONE_COMMA_FLAT,
    ONE_COMMA_SHARP,
    TWO_COMMA_FLAT,
    TWO_COMMA_SHARP,
    THREE_COMMA_FLAT,
    THREE_COMMA_SHARP,
    FOUR_COMMA_FLAT,
    //FOUR_COMMA_SHARP,
    FIVE_COMMA_SHARP,

    END
    ///\}
};

//---------------------------------------------------------
//   AccidentalBracket
//---------------------------------------------------------

enum struct AccidentalBracket : char {
    NONE,
    PARENTHESIS,
    BRACKET,
    BRACE, //! Deprecated; removed from the UI and kept here only for compatibility purposes
};

//---------------------------------------------------------
//   @@ Accidental
//   @P role        enum  (Accidental.AUTO, .USER) (read only)
//   @P isSmall     bool
//---------------------------------------------------------

struct Accidental final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::ACCIDENTAL)

public:

    Note *note() const;

    void set_subtype(loia::StrView s);

    void set_accidental_type(AccidentalType t);

    inline AccidentalType accidental_type() const { return accidental_type_; }

    inline void set_role(AccidentalRole r) {
        before_write();
        role_ = r;
    }

    inline AccidentalRole role() const { return role_; }

    inline AccidentalBracket bracket() const { return bracket_; }

    inline void set_bracket(AccidentalBracket val) {
        before_write();
        bracket_ = val;
    }

    bool parent_note_has_parentheses() const;

    inline bool is_small() const { return is_small_; }

    inline void set_small(bool val) {
        before_write();
        is_small_ = val;
    }

    SymId sym_id() const;

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid property_id) const;

    static AccidentalVal subtype2value(AccidentalType); // return effective pitch offset
    static SymId subtype2symbol(AccidentalType);
    static loia::StrView subtype2name(AccidentalType);
    static AccidentalType value2subtype(AccidentalVal);
    static AccidentalType value2_microtonal_subtype(AccidentalVal val, int quarter_off);
    static AccidentalType name2subtype(loia::StrView);

    static inline bool is_microtonal(AccidentalType t) { return t > AccidentalType::FLAT3; }

    static double subtype2cent_offset(AccidentalType);
    static AccidentalType cent_offset2_subtype(double cent_offset);

    inline int stacking_order() const { return ldata()->stacking_number + ldata()->stacking_order_offset; }

    int line() const;

    void compute_mag();
    void compute_mag(rendering::score::LayoutDataStore &store) const;

    struct LayoutData : public EngravingItem::LayoutData {
        struct Sym {
            SymId sym;
            double x;
            double y;

            inline Sym(SymId input_sym, double input_x, double input_y) : sym(input_sym), x(input_x), y(input_y) {}
        };

        loia::Vec<Sym> syms;
        int stacking_order_offset = 0;

        ld_field<int> stacking_number = {"[Accidental] stackingNumber", 0};
        ld_field<int> vertical_subgroup = {"[Accidental] verticalSubgroup", 0};
        ld_field<int> column = {"[Accidental] column", 0};

        inline bool is_valid() const { return EngravingItem::LayoutData::is_valid() && !syms.empty(); }
    };
    DECLARE_LAYOUTDATA_METHODS(Accidental)

    inline int stacking_order_offset() const { return stacking_order_offset_; }

    inline void set_stacking_order_offset(int v) {
        before_write();
        stacking_order_offset_ = v;
    }

private:

    friend struct Factory;

    Accidental(DummyParentOr<EngravingItem> parent);

    AccidentalType accidental_type_ = AccidentalType::NONE;
    AccidentalBracket bracket_ = AccidentalBracket::NONE;
    AccidentalRole role_ = AccidentalRole::AUTO;
    bool is_small_ = false;
    int stacking_order_offset_ = 0;
};

inline Accidental *to_accidental(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_accidental());
    return static_cast<Accidental *>(e);
}

inline const Accidental *to_accidental(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_accidental());
    return static_cast<const Accidental *>(e);
}

extern AccidentalVal sym2accidental_val(SymId id);
} // namespace engrave::score

export namespace engrave::score {
struct ParenthesisData {
    engrave::base::draw::PainterPath path;
    Shape shape;
    PointF pos;
    PointF offset;
    Color color;
    track_idx_t track = engrave::base::nidx;
    int z = 0;
    DirectionH direction = DirectionH::LEFT;
    double start_y = 0.0;
    double height = 0.0;
    double mid_point_thickness = 0.0;
    double end_point_thickness = 0.1;
    double shoulder_width = 0.0;
    double mag = 1.0;
    double intrinsic_mag = 1.0;
    SymId sym_id = SymId::NO_SYM;
    double sym_scale = 1.0;
    bool visible = true;
    bool autoplace = true;
    bool generated = false;

    inline PointF effective_pos() const noexcept { return pos + offset; }

    inline RectF bbox() const { return shape.bbox(); }

    inline double width() const { return shape.bbox().width(); }

    inline bool add_to_skyline() const noexcept { return visible && autoplace; }
};

struct Parenthesis : EngravingItem {
    friend struct TxTraits<Parenthesis>;
protected:
    Parenthesis(Parenthesis &&) noexcept = default;
public:

    DECLARE_CLASSOF(ElementType::PARENTHESIS)

private:
    M_PROPERTY2(DirectionH, direction, set_direction, DirectionH::LEFT)

public:
    static constexpr double parenthesis_end_width = 0.1;

    Parenthesis(DummyParentOr<EngravingItem> parent);
    Parenthesis(const Parenthesis &p);

    inline Segment *segment() const {
        return ownership_parent() && ownership_parent()->is_segment() ? to_segment(ownership_parent()) : nullptr;
    }

    PropertyValue get_property_impl(Pid) const;
    bool set_property_impl(Pid, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

    bool follow_parent_cur_color() const;
    void set_follow_parent_color(bool val);

    Color cur_color_impl() const;

    struct LayoutData : public EngravingItem::LayoutData {
        ld_field<engrave::base::draw::PainterPath> path = "[Parenthesis] path";
        ld_field<double> start_y = {"[Parenthesis] startY", 0.0};
        ld_field<double> height = {"[Parenthesis] height", 0.0};
        ld_field<double> mid_point_thickness = {"[Parenthesis] midPointThickness", 0.0};
        ld_field<double> end_point_thickness = {"[Parenthesis] endPointThickness", ::engrave::score::Parenthesis::parenthesis_end_width};
        ld_field<double> shoulder_width = {"[Parenthesis] endPointThickness", 0.0};
        ld_field<double> intrinsic_mag = {"[Parenthesis] intrinsicMag", 1.0}; // Mag separate from staff scale
        ld_field<SymId> sym_id = {"[Parenthesis] symId", SymId::NO_SYM};
        ld_field<double> sym_scale = {"[Parenthesis] symScale", 1.0};
    };

    DECLARE_LAYOUTDATA_METHODS(Parenthesis);

private:
    bool follow_parent_color_ = false;
};

inline Parenthesis *to_parenthesis(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_parenthesis());
    return static_cast<Parenthesis *>(e);
}

inline const Parenthesis *to_parenthesis(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_parenthesis());
    return static_cast<const Parenthesis *>(e);
}
} // namespace engrave::score

export namespace engrave::score {

//---------------------------------------------------------
//   @@ Arpeggio
//---------------------------------------------------------

enum struct AnchorRebaseDirection : unsigned char { UP, DOWN };

struct Arpeggio : EngravingItem {
    friend struct TxTraits<Arpeggio>;
protected:
    Arpeggio(Arpeggio &&) noexcept = default;

private:
    DECLARE_CLASSOF(ElementType::ARPEGGIO)

public:
    Arpeggio(const Arpeggio &a);
    ~Arpeggio();

    inline ArpeggioType arpeggio_type() const { return arpeggio_type_; }

    inline void set_arpeggio_type(ArpeggioType v) {
        before_write();
        arpeggio_type_ = v;
    }

    inline Chord *chord() const { return (Chord *) ownership_parent(); }

    void reset_impl();
    void spatium_changed_impl(double /*oldValue*/, double /*newValue*/);

    inline int authored_span() const noexcept { return span_; }

    int span() const;

    inline void set_span(int val) {
        before_write();
        span_ = loia::max(1, val);
    }

    inline track_idx_t end_track() const { return track() + span() - 1; }

    bool cross_staff() const;
    staff_idx_t v_staff_idx_impl() const;
    void find_and_attach_to_chords();
    void find_and_attach_to_rendered_chords();
    void find_and_attach_to_rendered_chords(rendering::score::LayoutDataStore &store) const;

    void detach_from_chords(track_idx_t strack, track_idx_t etrack);
    void rebase_start_anchor(AnchorRebaseDirection direction);
    void rebase_end_anchor(AnchorRebaseDirection direction);

    inline double user_len1() const { return user_len1_; }

    inline double user_len2() const { return user_len2_; }

    inline void set_user_len1(double v) {
        before_write();
        user_len1_ = v;
    }

    inline void set_user_len2(double v) {
        before_write();
        user_len2_ = v;
    }

    inline bool play_arpeggio() const { return play_arpeggio_; }

    inline void set_play_arpeggio(bool p) {
        before_write();
        play_arpeggio_ = p;
    }

    inline double stretch() const { return stretch_; }

    inline void set_stretch(double val) {
        before_write();
        stretch_ = val;
    }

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
        loia::Optional<int> span;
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
} // namespace engrave::score

export namespace engrave::score {
struct ChordBracket final : Arpeggio {
    friend struct TxTraits<ChordBracket>;
private:
    ChordBracket(ChordBracket &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::CHORD_BRACKET)

public:
    ChordBracket(const ChordBracket &cb);

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid property_id) const;

    void reset_impl();

    inline Spatium hook_length() const { return hook_length_; }

    inline DirectionV hook_pos() const { return hook_pos_; }

    inline bool right_side() const { return right_side_; }

private:
    friend struct Factory;

    ChordBracket(DummyParentOr<Chord> parent);

    Spatium hook_length_ = Spatium(1);
    DirectionV hook_pos_ = DirectionV::AUTO; // AUTO == both up and down hooks
    bool right_side_ = false;
};

inline ChordBracket *to_chord_bracket(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_chord_bracket());
    return static_cast<ChordBracket *>(e);
}

inline const ChordBracket *to_chord_bracket(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_chord_bracket());
    return static_cast<const ChordBracket *>(e);
}
} // namespace engrave::score

export namespace engrave::score {

//---------------------------------------------------------
//   @@ ChordLine
///    bezier line attached to top note of a chord
///    implements fall, doit, plop, bend
//---------------------------------------------------------

struct ChordLine final : EngravingItem {
    friend struct TxTraits<ChordLine>;
private:
    ChordLine(ChordLine &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::CHORDLINE)

public:

    inline Chord *chord() const { return (Chord *) (ownership_parent()); }

    void set_chord_line_type(ChordLineType);

    inline ChordLineType chord_line_type() const { return chord_line_type_; }

    inline bool is_straight() const { return straight_; }

    inline void set_straight(bool straight) {
        before_write();
        straight_ = straight;
    }

    inline bool is_wavy() const { return wavy_; }

    inline void set_wavy(bool wavy) {
        before_write();
        wavy_ = wavy;
    }

    inline void set_length_x(double length) {
        before_write();
        length_x_ = length;
    }

    inline double length_x() const { return length_x_; }

    inline void set_length_y(double length) {
        before_write();
        length_y_ = length;
    }

    inline double length_y() const { return length_y_; }

    inline void set_modified(bool m) {
        before_write();
        modified_ = m;
    }

    inline bool modified() const { return modified_; }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;
    void reset_property_impl(Pid);

    inline bool is_to_the_left() const { return chord_line_type_ == ChordLineType::PLOP || chord_line_type_ == ChordLineType::SCOOP; }

    inline bool is_below() const { return chord_line_type_ == ChordLineType::SCOOP || chord_line_type_ == ChordLineType::FALL; }

    inline bool play_chord_line() const { return play_chord_line_; }

    inline void set_play_chord_line(bool val) {
        before_write();
        play_chord_line_ = val;
    }

    void set_note(Note *note);

    Note *note() const;

    inline NoteId note_id() const noexcept { return note_; }

    SymId wave_sym() const;

    struct LegacyAbsolutePath {
        PainterPath path;
    };

    const PainterPath &legacy_absolute_path() const;
    void read_legacy_absolute_path(const PainterPath &);

    // Physical drawing-unit sources, independent of the derived layout cache.
    inline bool has_source_offsets() const { return has_source_offsets_; }

    inline bool has_default_path() const { return !modified_ && (!has_source_offsets_ || source_offsets_ == loia::Array<PointF, 4>{}); }

    inline const loia::Array<PointF, 4> &source_offsets() const { return source_offsets_; }

    loia::Expected<void, loia::StrView> read_source_offsets(const loia::Array<PointF, 4> &xml, double unit);
    loia::Expected<loia::Array<PointF, 4>, loia::StrView> xml_source_offsets() const;
    PainterPath source_offset_path(double spatium, double mag) const;
    void spatium_changed_impl(double old_value, double new_value);
    void local_spatium_changed_impl(double old_value, double new_value);

    static constexpr loia::Array<Pid, 8> appearance_properties{
        Pid::COLOR,           Pid::VISIBLE, Pid::Z, Pid::SIZE_SPATIUM_DEPENDENT, Pid::CHORD_LINE_TYPE, Pid::CHORD_LINE_STRAIGHT,
        Pid::CHORD_LINE_WAVY, Pid::PATH};

    struct AppearanceState {
        loia::Array<PropertyValue, 8> values;
        loia::Array<PropertyFlags, 8> flags;
        bool linked;
        bool offsets;
        bool modified;
        double length_x;
        double length_y;
        loia::Array<PointF, 4> controls;
        bool legacy_path;
    };

    AppearanceState appearance_state() const;
    void restore_appearance(const AppearanceState &);

    struct LayoutData : public EngravingItem::LayoutData {
        engrave::base::draw::PainterPath path;
    };
    DECLARE_LAYOUTDATA_METHODS(ChordLine)

private:

    friend struct TxAccess;
    friend struct Factory;
    friend struct CloneDispatch;

    ChordLine(DummyParentOr<Chord> parent);
    ChordLine(const ChordLine &);

    loia::Array<PointF, 4> offset_points(const loia::Array<PointF, 4> &, double spatium, double mag) const;
    void scale_offsets(double old_value, double new_value);
    bool has_source_offsets_ = false;
    loia::Array<PointF, 4> source_offsets_{};

    loia::Optional<LegacyAbsolutePath> legacy_path_;

    bool straight_ = false;
    bool wavy_ = false;

    ChordLineType chord_line_type_ = ChordLineType::NOTYPE;
    bool modified_ = false;
    double length_x_ = 0.0;
    double length_y_ = 0.0;
    bool play_chord_line_ = true;
    NoteId note_{};
};

inline ChordLine *to_chord_line(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_chord_line());
    return static_cast<ChordLine *>(e);
}

inline const ChordLine *to_chord_line(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_chord_line());
    return static_cast<const ChordLine *>(e);
}
} // namespace engrave::score

/**
 \file
 Definition of classes Chord, HelpLine and NoteList.
*/

export namespace engrave::score {

enum struct NoteType : unsigned char {
    ///.\{
    NORMAL = 0,
    ACCIACCATURA = 0x1,
    APPOGGIATURA = 0x2, // grace notes
    GRACE4 = 0x4,
    GRACE16 = 0x8,
    GRACE32 = 0x10,
    GRACE8_AFTER = 0x20,
    GRACE16_AFTER = 0x40,
    GRACE32_AFTER = 0x80,
    INVALID = 0xFF
    ///\}
};

constexpr NoteType operator|(NoteType t1, NoteType t2) {
    return static_cast<NoteType>(static_cast<unsigned char>(t1) | static_cast<unsigned char>(t2));
}

constexpr bool operator&(NoteType t1, NoteType t2) { return static_cast<unsigned char>(t1) & static_cast<unsigned char>(t2); }

enum struct PlayEventType : unsigned char {
    ///.\{
    AUTO, ///< Play events for all notes are calculated by MuseScore.
    USER, ///< Some play events are modified by user. Those events are written into the mscx file.
    ///.\}
};

// A filtered, non-owning query over a chord's grace notes. Iterators own their
// traversal state; neither the view nor its iterators write to the chord.
struct GraceNotesView {
    struct Iterator {
        using value_type = Chord *;
        using difference_type = loia::isize;
        using reference = Chord *;
        using pointer = Chord **;

        Score *score = nullptr;
        const loia::Vec<ChordId> *source = nullptr;
        loia::usize index = 0;
        bool after = false;
        bool filter_unplayable = false;

        inline Chord *operator*() const { return resolve_dom_handle(score, (*source)[after ? source->size() - 1 - index : index]); }

        Iterator &operator++();

        inline Iterator operator++(int) {
            auto previous = *this;
            ++*this;
            return previous;
        }

        bool operator==(const Iterator &) const = default;
        void skip_unmatched();
    };

    Score *score;
    const loia::Vec<ChordId> *source;
    bool after;
    bool filter_unplayable;

    inline Iterator begin() const {
        Iterator it{score, source, 0, after, filter_unplayable};
        it.skip_unmatched();
        return it;
    }

    inline Iterator end() const { return {score, source, source->size(), after, filter_unplayable}; }

    inline Iterator cbegin() const { return begin(); }

    inline Iterator cend() const { return end(); }

    inline bool empty() const { return begin() == end(); }

    inline loia::usize size() const {
        loia::usize count = 0;
        for (auto it = begin(), e = end(); it != e; ++it) {
            ++count;
        }
        return count;
    }

    inline Chord *front() const { return *begin(); }

    Chord *back() const;
    Chord *at(loia::usize index) const;

    inline Chord *operator[](loia::usize index) const { return at(index); }

    inline loia::Vec<Chord *> to_vec() const {
        loia::Vec<Chord *> res;
        for (Chord *c : *this) {
            res.push_back(c);
        }
        return res;
    }

    inline operator loia::Vec<Chord *>() const { return to_vec(); }
};

struct GraceNotesGroup : loia::Vec<Chord *> {
public:
    inline explicit GraceNotesGroup(const Chord *c = nullptr) noexcept : parent_value(c) {}

    inline const Chord *parent() const noexcept { return parent_value; }

    inline PointF pos() const noexcept { return pos_value; }

    void set_pos(double x, double y);

    inline const Shape &shape() const noexcept { return shape_value; }

    inline void set_shape(const Shape &s) { shape_value = s; }

    inline const Segment *appended_segment() const noexcept { return appended_segment_value; }

    inline void set_appended_segment(const Segment *s) noexcept { appended_segment_value = s; }

    void add_to_shape();
    void add_to_shape(rendering::score::LayoutDataStore &store);

private:
    const Chord *parent_value = nullptr;
    const Segment *appended_segment_value = nullptr; // the GraceNotesGroup is appended to this segment
    PointF pos_value;
    Shape shape_value;
};

///    Graphic representation of a chord.
///    Single notes are handled as degenerated chords.

struct NoteParenthesisInfo {
    explicit NoteParenthesisInfo(loia::Vec<Note *> n_list = {}, bool generated = false);
    NoteParenthesisInfo(const NoteParenthesisInfo &) = default;
    NoteParenthesisInfo &operator=(const NoteParenthesisInfo &) = default;
    NoteParenthesisInfo(NoteParenthesisInfo &&) noexcept = default;
    NoteParenthesisInfo &operator=(NoteParenthesisInfo &&) noexcept = default;
    ~NoteParenthesisInfo() noexcept = default;

    inline bool generated() const noexcept { return generated_; }

    loia::SmallVec<Note *, 4> notes() const;
    loia::SmallVec<Note *, 4> notes(Score *score) const;
    loia::SmallVec<const Note *, 4> notes(const Score *score) const;

    inline const loia::Vec<NoteId> &note_ids() const noexcept { return notes_; }

    bool contains(const Note *note) const noexcept;

    inline void set_score(Score *s) noexcept { score_ = s; }

    inline Score *score() noexcept { return score_; }

    inline const Score *score() const noexcept { return score_; }

    void insert_note(Note *note);
    void remove_note(Note *note);

private:
    bool generated_ = false;
    Score *score_ = nullptr;
    loia::Vec<NoteId> notes_;
};

using NoteParenthesisInfoList = loia::Vec<NoteParenthesisInfo>;

struct ChordLedgerLineData {
    PointF pos;
    RectF bbox;
    double len = 0.0;
    double line_width = 0.0;
    Color color;
    track_idx_t track = engrave::base::nidx;
    bool vertical = false;
    bool visible = true;
};

struct ChordStemData {
    LineF line;
    double beam_correction = 0.0;
    Spatium base_length = 0.0_sp;
    Spatium line_width = 0.0_sp;
    PointF pos;
    PointF offset;
    RectF bbox;
    Color color;
    int z = 2700;
    track_idx_t track = engrave::base::nidx;
    bool visible = true;
    bool autoplace = true;

    inline PointF effective_pos() const noexcept { return pos + offset; }

    inline double width() const noexcept { return bbox.width(); }

    inline double height() const noexcept { return bbox.height(); }

    inline bool add_to_skyline() const noexcept { return visible && autoplace; }

    inline void set_base_length(Spatium value) noexcept { base_length = Spatium(loia::abs(value.val())); }
};

struct ChordStemSlashData {
    LineF line;
    double stem_width = 0.0;
    PointF pos;
    PointF offset;
    RectF bbox;
    Color color;
    int z = 2200;
    track_idx_t track = engrave::base::nidx;
    bool visible = true;
    bool autoplace = true;

    inline PointF effective_pos() const noexcept { return pos + offset; }

    inline bool add_to_skyline() const noexcept { return visible && autoplace; }
};

struct ChordHookData {
    int hook_type = 0;
    SymId sym = SymId::NO_SYM;
    EngravingFont *score_font = nullptr;
    double symbols_size = 1.0;
    double sym_angle = 0.0;
    PointF pos;
    PointF offset;
    RectF bbox;
    Color color;
    int z = 2800;
    track_idx_t track = engrave::base::nidx;
    bool visible = true;
    bool autoplace = true;

    inline PointF effective_pos() const noexcept { return pos + offset; }

    inline double width() const noexcept { return bbox.width(); }

    inline double height() const noexcept { return bbox.height(); }

    inline bool add_to_skyline() const noexcept { return visible && autoplace; }

    inline void set_hook_type(int index, bool straight) {
        hook_type = index;
        sym = sym_id_for_index(index, straight);
    }

    //! @p index: the number of flags (positive: upwards, negative: downwards)
    //! @p straight: whether to use straight flags
    static SymId sym_id_for_index(int index, bool straight);
};

struct Chord final : ChordRest {
    friend struct TxTraits<Chord>;
private:
    Chord(Chord &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::CHORD)

public:
    AuthoredOverrideTable authored_overrides;

    ~Chord();
    Chord &operator=(const Chord &) = delete;

    inline void clear_dom_links_for_tx() noexcept {
        articulations_.clear();
        tremolo_single_chord_ = {};
        tremolo_two_chord_ = {};
        arpeggio_ = {};
        span_arpeggio_ = {};
        grace_notes_.clear();
        notes_.clear();
        starting_spanners_.clear();
        ending_spanners_.clear();
        ChordRest::clear_dom_links_for_tx();
    }

    void scan_elements_impl(loia::FnRef<void(const EngravingItem *)> func) const;

    EngravingItem *linked_clone_impl();

    void unlink_tracked_impl();

    void set_score_impl(Score *s);
    double intrinsic_mag_impl() const;
    double mag_impl() const;
    double note_head_width() const;

    void set_color_impl(const Color &c);
    void set_stem_direction(DirectionV d);

    inline DirectionV stem_direction() const { return stem_direction_; }

    Chord *prev();
    const Chord *prev() const;
    Chord *next();
    const Chord *next() const;

    using LedgerLineData = ChordLedgerLineData;
    using StemData = ChordStemData;
    using StemSlashData = ChordStemSlashData;
    using HookData = ChordHookData;

    inline const loia::Vec<LedgerLineData> &ledger_lines() const { return ldata()->ledger_lines; }

    void resize_ledger_lines_to(loia::usize new_size);
    void resize_ledger_lines_to(loia::usize new_size, rendering::score::LayoutDataStore &store) const;

    inline double default_stem_length() const { return ldata()->default_stem_length; }

    void set_beam_extension(double extension);
    void set_beam_extension(double extension, rendering::score::LayoutDataStore &store) const;

    inline DomHandleRange<Note> notes() const noexcept { return DomHandleRange<Note>(score_, notes_.as_span()); }

    inline const loia::Vec<NoteId> &note_ids() const noexcept { return notes_; }

    inline loia::Vec<NoteId> &mut_note_ids() noexcept { return notes_; }

    inline void clear_notes() {
        before_write();
        notes_.clear();
    }

    void delete_all_notes();
    bool detach_note(const Note *note);

    inline const NoteParenthesisInfoList &note_parentheses() const { return note_parens_; }

    inline void sync_note_parentheses_score(Score *s) noexcept {
        for (auto &info : note_parens_) info.set_score(s);
    }

    const NoteParenthesisInfo *find_note_parenthesis_info(const Note *note) const;
    loia::usize parenthesis_group_index(const NoteParenthesisInfo *info) const;
    const NoteParenthesisInfo *matching_parenthesis_group(const NoteParenthesisInfo &group) const;
    void add_note_parenthesis_info(NoteParenthesisInfo note_paren_info);
    void remove_note_parenthesis_info(const NoteParenthesisInfo *note_paren_info);
    void add_note_to_parenthesis_info(Note *note, NoteParenthesisInfo *group);
    void remove_note_from_parenthesis_info(Note *note, const NoteParenthesisInfo *group);

    bool is_chord_playable() const;
    void set_is_chord_playable(const bool is_playable);

    // Chord has at least one Note
    Note *up_note() const;
    Note *down_note() const;
    int up_string() const;
    int down_string() const;
    loia::Vec<int> note_distances() const;

    double max_head_width() const;

    Note *find_note(int pitch, int skip = 0) const;

    inline const StemData *stem() const { return has_layout_data() && ldata()->stem ? &*ldata()->stem : nullptr; }

    inline StemData *mut_stem() { return has_layout_data() && ldata()->stem ? &*mutldata()->stem : nullptr; }

    inline StemData *mut_stem(rendering::score::LayoutDataStore &store) const {
        const auto *existing = store.find(*this);
        return existing && existing->stem ? &*store.mut_data(*this)->stem : nullptr;
    }

    inline double stem_length() const {
        const StemData *s = stem();
        return s ? absolute_from_spatium(s->base_length + stem_user_length()) : 0.0;
    }

    inline double stem_line_width_mag() const {
        const StemData *s = stem();
        return s ? absolute_from_spatium(s->line_width) * intrinsic_mag() : 0.0;
    }

    inline PointF stem_flag_position() const {
        const StemData *s = stem();
        if (!s) return PointF();
        const double len = stem_length();
        return s->effective_pos() + PointF(s->bbox.left(), up() ? -len : len);
    }

    inline RectF stem_page_bounding_rect() const {
        const StemData *s = stem();
        return s ? s->bbox.translated(page_pos() + s->effective_pos()) : RectF();
    }

    inline Spatium stem_user_length() const { return stem_override_.user_length; }

    inline void set_stem_user_length(Spatium value) {
        before_write();
        stem_override_.user_length = value;
    }

    Arpeggio *arpeggio() const;

    inline ArpeggioId arpeggio_id() const noexcept { return arpeggio_; }

    void set_arpeggio(Arpeggio *a);

    Arpeggio *span_arpeggio() const;
    Arpeggio *authored_span_arpeggio() const;

    inline ArpeggioId span_arpeggio_id() const noexcept { return span_arpeggio_; }

    void set_span_arpeggio(Arpeggio *a);
    void set_layout_span_arpeggio(Arpeggio *a);
    void set_layout_span_arpeggio(const Arpeggio *a, rendering::score::LayoutDataStore &store) const;
    void clear_layout_span_arpeggio(const Arpeggio *expected = nullptr);
    void clear_layout_span_arpeggio(const Arpeggio *expected, rendering::score::LayoutDataStore &store) const;

    void change_span_arpeggio(Arpeggio *a);

    TremoloType tremolo_type() const;

    inline TremoloTwoChord *tremolo_two_chord() const noexcept { return resolve_dom_handle(score_, tremolo_two_chord_); }

    inline TremoloTwoChordId tremolo_two_chord_id() const noexcept { return tremolo_two_chord_; }

    inline TremoloSingleChord *tremolo_single_chord() const noexcept { return resolve_dom_handle(score_, tremolo_single_chord_); }

    inline TremoloSingleChordId tremolo_single_chord_id() const noexcept { return tremolo_single_chord_; }

    void set_tremolo_two_chord(TremoloTwoChord *tr, bool apply_logic = true);
    void set_tremolo_single_chord(TremoloSingleChord *tr);

    ChordLine *chord_line() const;

    // Whether a glissando, guitar bend, or minimum-length note line ends on one of
    // this chord's notes. Derived on demand so no spanner_back edit can leave it stale.
    bool ends_note_anchored_line() const;

    inline const StemSlashData *stem_slash() const { return has_layout_data() && ldata()->stem_slash ? &*ldata()->stem_slash : nullptr; }

    inline StemSlashData *mut_stem_slash() { return has_layout_data() && ldata()->stem_slash ? &*mutldata()->stem_slash : nullptr; }

    inline StemSlashData *mut_stem_slash(rendering::score::LayoutDataStore &store) const {
        const auto *existing = store.find(*this);
        return existing && existing->stem_slash ? &*store.mut_data(*this)->stem_slash : nullptr;
    }

    inline bool show_stem_slash() const { return show_stem_slash_; }

    void set_show_stem_slash_in_advance();
    void request_show_stem_slash(bool show);

    inline void set_show_stem_slash(bool show) {
        before_write();
        show_stem_slash_ = show;
    }

    bool slash() const;
    void set_slash(bool flag, bool stemless);
    void remove_markings_impl(bool keep_tremolo = false);

    inline DomHandleRange<Chord> grace_notes() const noexcept { return DomHandleRange<Chord>(score_, grace_notes_.as_span()); }

    inline const loia::Vec<ChordId> &grace_note_ids() const noexcept { return grace_notes_; }

    loia::Vec<Chord *> all_grace_chords_of_main_chord();

    void remove_all_grace_notes();

    GraceNotesView grace_notes_before(bool filter_unplayable = false) const;
    GraceNotesView grace_notes_after(bool filter_unplayable = false) const;

    inline loia::usize grace_index() const { return grace_index_; }

    inline void set_grace_index(loia::usize val) {
        before_write();
        grace_index_ = val;
    }

    Chord *grace_note_at(loia::usize idx) const;

    inline int line(bool up) const { return up ? up_line() : down_line(); }

    inline int line() const { return ldata()->up ? up_line() : down_line(); }

    int up_line() const;
    int down_line() const;
    double right_edge_impl() const;

    bool under_beam() const;

    inline const HookData *hook() const { return has_layout_data() && ldata()->hook ? &*ldata()->hook : nullptr; }

    inline HookData *mut_hook() { return has_layout_data() && ldata()->hook ? &*mutldata()->hook : nullptr; }

    inline HookData *mut_hook(rendering::score::LayoutDataStore &store) const {
        const auto *existing = store.find(*this);
        return existing && existing->hook ? &*store.mut_data(*this)->hook : nullptr;
    }

    PointF hook_smufl_anchor() const;

    void add_impl(EngravingItem *);
    void remove_impl(EngravingItem *);

    PointF page_pos_impl() const; ///< position in page coordinates
    void cmd_update_notes(AccidentalState *, staff_idx_t staff_idx);

    inline NoteType note_type() const { return note_type_; }

    void set_note_type(NoteType t);

    inline bool is_grace() const { return note_type_ != NoteType::NORMAL; }

    void to_grace_after();

    bool is_pre_bend_or_grace_bend_start() const;
    bool is_grace_bend_end() const;

    inline bool is_trill_cue_note() const { return is_trill_cue_note_; }

    void set_is_trill_cue_note(bool v);

    void set_track_impl(track_idx_t val);

    inline double dot_pos_x() const { return ldata()->dot_pos_x; }

    inline bool no_stem() const { return no_stem_; }

    inline void set_no_stem(bool val) {
        before_write();
        no_stem_ = val;
    }

    inline double space_lw() const { return ldata()->space_lw; }

    inline double space_rw() const { return ldata()->space_rw; }

    inline AutoOnOff combine_voice() const { return combine_voice_; }

    inline void set_combine_voice(AutoOnOff v) {
        before_write();
        combine_voice_ = v;
    }

    bool should_combine_voice() const;
    static bool combine_voice(const Chord *chord1, const Chord *chord2);

    inline PlayEventType play_event_type() const { return play_event_type_; }

    inline void set_play_event_type(PlayEventType v) {
        before_write();
        play_event_type_ = v;
    }

    TremoloChordType tremolo_chord_type() const;

    inline DomHandleRange<Articulation> articulations() const noexcept {
        return DomHandleRange<Articulation>(score_, articulations_.as_span());
    }

    inline const loia::Vec<ArticulationId> &articulation_ids() const noexcept { return articulations_; }

    loia::FlatSet<SymId> articulation_symbol_ids() const;
    Articulation *has_articulation(const Articulation *) const;
    Tapping *tapping() const;

    inline bool has_single_articulation() const { return articulations_.size() == 1; }

    void update_articulations(const loia::FlatSet<SymId> &new_articulation_ids,
                              ArticulationsUpdateMode replace_mode = ArticulationsUpdateMode::INSERT);

    void local_spatium_changed_impl(double old_value, double new_value);
    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

    void reset_impl();

    void sort_notes();

    Chord *next_tied_chord(bool backwards = false, bool same_size = true) const;

    Fraction end_tick_including_tied() const;

    Note *first_grace_or_note() const;

    void change_property_impl(Pid id, const PropertyValue &new_value, PropertyFlags ps);

    void style_changed_impl();

    inline bool allow_kerning_above() const { return ldata()->allow_kerning_above; }

    inline bool allow_kerning_below() const { return ldata()->allow_kerning_below; }

    void compute_kerning_exceptions();
    void compute_kerning_exceptions(rendering::score::LayoutDataStore &store) const;

    Ornament *find_ornament(bool for_playback = false) const;

    loia::SmallVec<Spanner *, 4> starting_spanners() const;
    loia::SmallVec<Spanner *, 4> ending_spanners() const;

    inline const loia::FlatSet<SpannerId> &starting_spanner_ids() const noexcept { return starting_spanners_; }

    inline const loia::FlatSet<SpannerId> &ending_spanner_ids() const noexcept { return ending_spanners_; }

    void add_starting_spanner(Spanner *spanner);
    void remove_starting_spanner(Spanner *spanner);
    void add_ending_spanner(Spanner *spanner);
    void add_layout_ending_spanner(Spanner *spanner);
    void add_layout_ending_spanner(const Spanner *spanner, rendering::score::LayoutDataStore &store) const;
    void remove_ending_spanner(Spanner *spanner);

    void remove_spanner_borrowers(auto is_retired) {
        starting_spanners_.erase_if(is_retired);
        ending_spanners_.erase_if(is_retired);
    }

    bool should_have_stem() const;
    bool should_have_hook() const;

    double up_pos_impl() const;
    double down_pos_impl() const;

    struct StartEndSlurs {
        bool start_up = false;
        bool start_down = false;
        bool end_up = false;
        bool end_down = false;

        inline void reset() {
            start_up = false;
            start_down = false;
            end_up = false;
            end_down = false;
        }
    };

    inline StartEndSlurs &start_end_slurs() { return mutldata()->start_end_slurs; }

    inline StartEndSlurs &start_end_slurs(rendering::score::LayoutDataStore &store) const { return store.mut_data(*this)->start_end_slurs; }

    bool all_notes_tied_to_next() const;
    bool all_elements_invisible() const;

    using ParenthesisData = ::engrave::score::ParenthesisData;

    struct ParenthesisGroup {
        NoteParenthesisInfo info;
        ParenthesisData left;
        ParenthesisData right;
    };

    const loia::Vec<ParenthesisGroup> &layout_parentheses() const;
    const ParenthesisGroup *layout_parenthesis_group(const Note *note) const;

    struct SpanLinksData {
        ArpeggioId span_arpeggio{};
        bool has_span_arpeggio = false;
        loia::Vec<SpannerId> layout_ending_spanners;
    };

    struct LayoutData : ChordRest::LayoutData {
        double space_lw = 0.0;
        double space_rw = 0.0;
        double default_stem_length = 0.0;
        bool allow_kerning_above = true;
        bool allow_kerning_below = true;
        StartEndSlurs start_end_slurs;
        bool has_jianpu_band_top = false;
        double dot_pos_x = 0.0;
        // The up note's y where the Jianpu voice bands last put it: the system's slur
        // segments were laid out against it (ChordLayout::layout_voice_offsets).
        double jianpu_band_top = 0.0;
        loia::Vec<ParenthesisGroup> parentheses;
        loia::Optional<StemData> stem;
        ColdField<HookData> hook;
        ColdField<StemSlashData> stem_slash;
        ColdField<SpanLinksData> span_links;
        loia::Vec<LedgerLineData> ledger_lines;
    };
    DECLARE_LAYOUTDATA_METHODS(Chord)

private:

    friend struct TxAccess;
    friend struct Factory;
    friend struct CloneDispatch;
    friend struct TremoloTwoChord;

    Chord(DummyParentOr<Segment> parent);
    Chord(const Chord &, Chord *link_source = nullptr);

    void detach_tremolo_two_chord(TremoloTwoChord *cur);

    void process_siblings(loia::FnRef<void(EngravingItem *)> func) const;

    loia::Vec<NoteId> notes_; // sorted to decreasing line step
    NoteParenthesisInfoList note_parens_;

    struct StemOverride {
        Spatium user_length = 0.0_sp;
    };

    StemOverride stem_override_;

    ArpeggioId arpeggio_{};      // arpeggio which starts on the chord
    ArpeggioId span_arpeggio_{}; // arpeggio which spans over this chord

    TremoloTwoChordId tremolo_two_chord_{};
    TremoloSingleChordId tremolo_single_chord_{};

    loia::Vec<ChordId> grace_notes_; // storage for all grace notes
    loia::usize grace_index_ = 0;    // if this is a grace note, index in parent list

    bool is_trill_cue_note_ = false;

    DirectionV stem_direction_ = DirectionV::AUTO;
    NoteType note_type_ = NoteType::NORMAL; // mark grace notes: acciaccatura and appoggiatura
    bool show_stem_slash_ = false;
    AutoOnOff combine_voice_ = AutoOnOff::AUTO;
    bool no_stem_ = false;
    PlayEventType play_event_type_ = PlayEventType::AUTO; // play events were modified by user

    loia::FlatSet<SpannerId> starting_spanners_; // spanners starting on this item
    loia::FlatSet<SpannerId> ending_spanners_;   // spanners ending on this item

    loia::Vec<ArticulationId> articulations_;
};

inline Chord *to_chord(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_chord());
    return static_cast<Chord *>(e);
}

inline const Chord *to_chord(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_chord());
    return static_cast<const Chord *>(e);
}
} // namespace engrave::score

export namespace engrave::score {
enum struct AccidentalType : unsigned char;
enum struct NoteType : unsigned char;

inline constexpr int max_dots = 4;

// LINE ATTACHMENT POINT
// Represents the attachment point of any line (tie, slur, glissando...)
// with respect to the note. Each note can hold a vector of line attach points, which
// it may use to make spacing decision with the surrounding items.
struct LineAttachPoint {
    inline LineAttachPoint(const EngravingItem *l, double x, double y, bool start) : line_(l), pos_(PointF(x, y)), start_(start) {}

    inline const EngravingItem *line() const { return line_; }

    inline const PointF pos() const { return pos_; }

    inline bool start() const { return start_; }

private:
    const EngravingItem *line_ = nullptr;
    PointF pos_ = PointF(0.0, 0.0);
    bool start_ = true;
};

struct NoteHead final : Symbol {
    friend struct TxTraits<NoteHead>;
private:
    NoteHead(NoteHead &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::NOTEHEAD)

public:
    NoteHead(DummyParentOr<Note> parent);

    inline NoteHead(const NoteHead &nh) : Symbol(ElementType::NOTEHEAD, nh) {}

    NoteHead &operator=(const NoteHead &) = delete;

    NoteHeadGroup head_group() const;
};

inline NoteHead *to_note_head(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_note_head());
    return static_cast<NoteHead *>(e);
}

inline const NoteHead *to_note_head(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_note_head());
    return static_cast<const NoteHead *>(e);
}

inline const int invalid_line = -10000;

///    Graphic representation of a note.
//
//   @P accidental       Accidental       note accidental (null if none)
//   @P accidentalType   int              note accidental type
//   @P dotsCount        int              number of note dots (read only)
//   @P elements         array[EngravingItem]   list of elements attached to notehead
//   @P fret             int              fret number in tablature
//   @P ghost            bool             ghost note (guitar: death note)
//   @P headScheme       enum (NoteHeadScheme.HEAD_AUTO, .HEAD_NORMAL, .HEAD_PITCHNAME, .HEAD_PITCHNAME_NO_ACCIDENTALS, .HEAD_PITCHNAME_GERMAN, .HEAD_PITCHNAME_GERMAN_NO_ACCIDENTALS, .HEAD_SHAPE_NOTE_4, .HEAD_SHAPE_NOTE_7_AIKIN, .HEAD_SHAPE_NOTE_7_FUNK, .HEAD_SHAPE_NOTE_7_WALKER, .HEAD_SOLFEGE, .HEAD_SOLFEGE_FIXED)
//   @P headGroup        enum (NoteHeadGroup.HEAD_NORMAL, .HEAD_BREVIS_ALT, .HEAD_CROSS, .HEAD_DIAMOND, .HEAD_DO, .HEAD_FA, .HEAD_LA, .HEAD_MI, .HEAD_RE, .HEAD_SLASH, .HEAD_LARGE_DIAMOND, .HEAD_SOL, .HEAD_TI, .HEAD_XCIRCLE, .HEAD_TRIANGLE)
//   @P headType         enum (NoteHeadType.HEAD_AUTO, .HEAD_BREVIS, .HEAD_HALF, .HEAD_QUARTER, .HEAD_WHOLE)
//   @P hidden           bool             hidden, not played note (read only)
//   @P line             int              notehead position (read only)
//   @P mirror           bool             mirror notehead on x axis (read only)
//   @P pitch            int              midi pitch
//   @P play             bool             play note
//   @P ppitch           int              actual played midi pitch (honoring ottavas) (read only)
//   @P isSmall          bool             small notehead
//   @P string           int              string number in tablature
//   @P subchannel       int              midi subchannel (for midi articulation) (read only)
//   @P tieBack          Tie              note backward tie (null if none, read only)
//   @P tieFor           Tie              note forward tie (null if none, read only)
//   @P tpc              int              tonal pitch class, as per concert pitch setting
//   @P tpc1             int              tonal pitch class, non transposed
//   @P tpc2             int              tonal pitch class, transposed
//   @P tuning           float            tuning offset in cent
//   @P userDotPosition  enum (Direction.AUTO, Direction.DOWN, Direction.UP)
//   @P userMirror       enum (DirectionH.AUTO, DirectionH.LEFT, DirectionH.RIGHT)
//   @P veloOffset       int
//   @P veloType         enum (Note.OFFSET_VAL, Note.USER_VAL)

struct Note final : EngravingItem {
    friend struct TxTraits<Note>;
private:
    Note(Note &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::NOTE)

public:
    AuthoredOverrideTable authored_overrides;

    enum struct SlideType : unsigned char { UNDEFINED = 0, UP_TO_NOTE, DOWN_TO_NOTE, UP_FROM_NOTE, DOWN_FROM_NOTE };

    enum DisplayFretOption : signed char { HIDE = -1, NO_HARMONIC, NATURAL_HARMONIC, ARTIFICIAL_HARMONIC };

    ~Note();

    inline void clear_dom_links_for_tx() noexcept {
        accidental_ = {};
        el_.clear();
        tie_for_ = {};
        tie_back_ = {};
        spanner_for_.clear();
        spanner_back_.clear();
        EngravingItem::clear_dom_links_for_tx();
    }

    inline void rebind_jump_points_after_restore() noexcept { jump_points_.rebind_owner(this); }

    loia::Vec<Note *> compound_notes();

    Note &operator=(const Note &) = delete;

    inline Chord *chord() const noexcept {
        const ObjectId p = parent_id();
        return p.type() == ElementType::CHORD ? resolve_dom_handle(score_, DomHandle<Chord>{p.id}) : nullptr;
    }

    void set_ownership_parent(DummyParentOr<Chord> ch);

    void unlink_tracked_impl();

    double mag_impl() const;
    const EngravingItem *element_base_impl() const;

    void scan_elements_impl(loia::FnRef<void(const EngravingItem *)> func) const;
    void set_track_impl(track_idx_t val);

    staff_idx_t v_staff_idx_impl() const;

    int play_ticks() const;
    Fraction play_ticks_fraction() const;

    double head_width() const;
    double head_height() const;
    double tab_head_width(const StaffType *tab = 0) const;
    double tab_head_height(const StaffType *tab = 0) const;
    PointF stem_down_nw() const;
    PointF stem_up_se() const;
    double bbox_x_shift() const;
    double notehead_center_x() const;
    double bbox_right_pos() const;
    double head_body_width() const;
    double outside_tie_attach_x(bool up) const;

    inline NoteHeadScheme head_scheme() const { return head_scheme_; }

    void update_head_group(const NoteHeadGroup head_group);

    NoteHeadGroup head_group() const;
    NoteHeadGroup display_head_group() const;

    inline loia::Optional<NoteHeadGroup> authored_head_group() const noexcept {
        return head_group_ == NoteHeadGroup::HEAD_INVALID ? loia::nullopt : loia::Optional<NoteHeadGroup>(head_group_);
    }

    inline bool has_authored_head_group() const noexcept { return head_group_ != NoteHeadGroup::HEAD_INVALID; }

    inline void clear_authored_head_group() noexcept {
        before_write();
        head_group_ = NoteHeadGroup::HEAD_INVALID;
    }

    inline NoteHeadType head_type() const { return head_type_; }

    void set_head_scheme(NoteHeadScheme val);
    void set_head_group(NoteHeadGroup val);
    void set_head_type(NoteHeadType t);

    void set_pitch(int val, bool notify_about_changed = true);
    void set_pitch(int pitch, int tpc1, int tpc2);

    inline int pitch() const { return pitch_; }

    inline double cent_offset() const { return cent_offset_; }

    inline void set_cent_offset(double v) {
        before_write();
        cent_offset_ = v;
    }

    inline int quarter_tone_offset() const { return static_cast<int>(loia::round(cent_offset_ / 50)); }

    int ottave_capo_fret() const;
    int linked_ottava_pitch_offset() const;
    int ppitch() const; // playback pitch
    int epitch() const; // effective pitch
    int octave() const;
    int playing_octave() const;

    inline double tuning() const { return tuning_; }

    inline void set_tuning(double v) {
        before_write();
        tuning_ = v;
    }

    double playing_tuning() const;

    int transposition() const;

    inline bool fixed() const { return fixed_; }

    inline void set_fixed(bool v) {
        before_write();
        fixed_ = v;
    }

    inline int fixed_line() const { return fixed_line_; }

    inline void set_fixed_line(int v) {
        before_write();
        fixed_line_ = v;
    }

    int tpc() const;

    inline int tpc1() const { return tpc_[0]; } // non transposed tpc

    inline int tpc2() const { return tpc_[1]; } // transposed tpc

    void set_tpc(int v);

    inline void set_tpc1(int v) {
        before_write();
        tpc_[0] = v;
    }

    inline void set_tpc2(int v) {
        before_write();
        tpc_[1] = v;
    }

    void set_tpc_from_pitch(Prefer prefer = Prefer::NEAREST);
    int tpc1default(int pitch) const;
    int tpc2default(int pitch) const;
    int transpose_tpc(int tpc) const;

    int playing_tpc() const;

    inline Accidental *accidental() const noexcept { return resolve_dom_handle(score_, accidental_); }

    inline AccidentalId accidental_id() const noexcept { return accidental_; }

    void set_accidental(Accidental *a);

    AccidentalType accidental_type() const;
    void set_accidental_type(AccidentalType type);

    int line() const;

    inline int authored_line() const noexcept { return fixed() ? fixed_line_ : line_; }

    inline void set_line(int n) {
        before_write();
        line_ = n;
        if (!LayoutReadBarrier::active() && has_layout_data()) {
            mutldata()->layout_line = invalid_line;
        }
    }

    inline int fret() const { return fret_; }

    inline void set_fret(int val) {
        before_write();
        fret_ = val;
    }

    inline float harmonic_fret() const { return harmonic_fret_; }

    inline void set_harmonic_fret(float val) {
        before_write();
        harmonic_fret_ = val;
    }

    inline int harmonic_pitch_offset() const { return harmonic_pitch_offset_; }

    inline void set_harmonic_pitch_offset(int val) {
        before_write();
        harmonic_pitch_offset_ = val;
    }

    inline DisplayFretOption display_fret() const { return display_fret_; }

    inline void set_display_fret(DisplayFretOption val) {
        before_write();
        display_fret_ = val;
    }

    inline loia::String fret_string() const { return ldata()->fret_string; }

    inline int string() const { return string_; }

    inline void set_string(int val) {
        before_write();
        string_ = val;
    }

    int string_or_line() const;

    inline engrave::base::mpe::NoteAttack attack() const noexcept { return attack_; }

    inline void set_attack(engrave::base::mpe::NoteAttack val) noexcept {
        before_write();
        attack_ = val;
    }

    inline bool ghost() const noexcept { return attack_ == engrave::base::mpe::NoteAttack::GHOST; }

    bool derived_bend_ghost() const;

    inline bool display_ghost() const {
        const auto *ld = ldata();
        const bool effective = ghost() || derived_bend_ghost();
        return is_layout_data_current() ? ld->ghost.value_or(effective) : effective;
    }

    inline bool display_visible() const {
        const auto *ld = ldata();
        return is_layout_data_current() ? ld->visible.value_or(visible()) : visible();
    }

    bool collect_for_drawing_impl() const;

    inline void set_ghost(bool val) noexcept {
        before_write();
        if (val) {
            attack_ = engrave::base::mpe::NoteAttack::GHOST;
        } else if (attack_ == engrave::base::mpe::NoteAttack::GHOST) {
            attack_ = engrave::base::mpe::NoteAttack::NORMAL;
        }
    }

    inline bool dead_note() const noexcept { return attack_ == engrave::base::mpe::NoteAttack::DEAD; }

    inline void set_dead_note(bool dead_note) noexcept {
        before_write();
        if (dead_note) {
            attack_ = engrave::base::mpe::NoteAttack::DEAD;
        } else if (attack_ == engrave::base::mpe::NoteAttack::DEAD) {
            attack_ = engrave::base::mpe::NoteAttack::NORMAL;
        }
    }

    inline bool fret_conflict() const { return fret_conflict_; }

    inline void set_fret_conflict(bool val) {
        before_write();
        fret_conflict_ = val;
    }

    void add_impl(EngravingItem *);
    void remove_impl(EngravingItem *);

    inline bool is_small() const { return is_small_; }

    void set_small(bool val);

    inline bool play() const { return play_; }

    inline void set_play(bool val) {
        before_write();
        play_ = val;
    }

    GuitarBend *bend_for() const;
    GuitarBend *bend_back() const;
    GuitarBend *dive_for() const;
    GuitarBend *dive_back() const;

    Tie *tie_for() const;
    Tie *tie_back() const;

    inline TieId tie_for_id() const noexcept { return tie_for_; }

    inline TieId tie_back_id() const noexcept { return tie_back_; }

    Tie *tie_for_non_partial() const;
    Tie *tie_back_non_partial() const;
    LaissezVib *laissez_vib() const;
    PartialTie *incoming_partial_tie() const;
    PartialTie *outgoing_partial_tie() const;
    void set_tie_for(Tie *t);
    void set_tie_back(Tie *t);
    Note *first_tied_note(bool ignore_playback = true);
    const Note *first_tied_note(bool ignore_playback = true) const;
    Note *last_tied_note(bool ignore_playback = true);
    const Note *last_tied_note(bool ignore_playback = true) const;

    int unison_index() const;
    void disconnect_tied_notes();
    void connect_tied_notes();

    void setup_after_read(const Fraction &tick, bool repair_pitch, bool legacy_heads);

    inline bool hidden() const { return hidden_; }

    inline void set_hidden(bool val) {
        before_write();
        hidden_ = val;
    }

    inline bool dots_hidden() const { return ldata()->dots_hidden; }

    NoteType note_type() const;

    inline DomHandleRange<EngravingItem> el() const noexcept { return DomHandleRange<EngravingItem>(score_, el_.as_span()); }

    inline const loia::Vec<ItemId> &el_ids() const noexcept { return el_; }

    inline int subchannel() const { return subchannel_; }

    inline void set_subchannel(int val) {
        before_write();
        subchannel_ = val;
    }

    inline DirectionH user_mirror() const { return user_mirror_; }

    inline void set_user_mirror(DirectionH d) {
        before_write();
        user_mirror_ = d;
    }

    inline DirectionV user_dot_position() const { return user_dot_position_; }

    inline void set_user_dot_position(DirectionV d) {
        before_write();
        user_dot_position_ = d;
    }

    inline DirectionV dot_position() const { return ldata()->dot_position; }

    bool dot_is_up() const; // actual dot position

    void reset_impl();

    float user_velocity_fraction() const;

    inline int user_velocity() const { return user_velocity_; }

    inline void set_user_velocity(int v) {
        before_write();
        user_velocity_ = v;
    }

    inline const NoteDotData *dot(int n) const { return n >= 0 && loia::usize(n) < dots().size() ? &dots()[n] : nullptr; }

    const loia::Vec<NoteDotData> &dots() const;

    struct JianpuOctaveDotData {
        PointF pos;
        RectF bbox;
        double radius = 0.0;
        double len = 0.0;
        track_idx_t track = engrave::base::nidx;
        bool above = false;
        bool visible = true;
    };

    const loia::Vec<JianpuOctaveDotData> &jianpu_octave_dots() const;

    inline loia::String jianpu_digit() const { return has_layout_data() ? ldata()->jianpu.read().jianpu_digit : loia::String(); }

    inline loia::String jianpu_accidental() const { return has_layout_data() ? ldata()->jianpu.read().jianpu_accidental : loia::String(); }

    void update_accidental(AccidentalState *);
    void update_line();
    loia::Optional<int> compute_line() const;
    void update_layout_line();
    void update_layout_line(rendering::score::LayoutDataStore &store) const;
    void set_nval(const NoteVal &, Fraction = {-1, 1});

    inline loia::Span<const NoteEvent> play_events() const {
        static const NoteEvent default_event{};
        if (implicit_event_) return {&default_event, 1};
        return play_events_.as_span();
    }

    inline NoteEvent *note_event(int idx) {
        if (implicit_event_) {
            play_events_.emplace_back();
            implicit_event_ = false;
        }
        return &play_events_[idx];
    }

    inline void set_play_events(const NoteEventList &l) {
        before_write();
        implicit_event_ = l.size() == 1 && l.front().is_default();
        if (implicit_event_)
            play_events_ = NoteEventList{};
        else
            play_events_ = l;
    }

    loia::SmallVec<Spanner *, 4> spanner_for() const;
    loia::SmallVec<Spanner *, 4> spanner_back() const;

    inline const loia::Vec<SpannerId> &spanner_for_ids() const noexcept { return spanner_for_; }

    inline const loia::Vec<SpannerId> &spanner_back_ids() const noexcept { return spanner_back_; }

    void add_spanner_back(Spanner *e);
    bool remove_spanner_back(Spanner *e);
    void add_spanner_for(Spanner *e);
    bool remove_spanner_for(Spanner *e);

    bool transpose_diatonic(int interval, bool keep_alterations, bool use_double_accidentals);
    bool transpose(Interval interval, bool use_double_sharps_flats);

    void local_spatium_changed_impl(double old_value, double new_value);
    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;
    void style_changed_impl();

    void set_score_impl(Score *s);

    static SymId note_head(int direction, NoteHeadGroup, NoteHeadType, int tpc, Key key, NoteHeadScheme scheme);
    static SymId note_head(int direction, NoteHeadGroup, NoteHeadType);
    NoteVal note_val() const;

    loia::Vec<Note *> tied_notes();

    inline void set_off_time_type(int v) {
        before_write();
        off_time_type_ = v;
    }

    inline void set_on_time_type(int v) {
        before_write();
        on_time_type_ = v;
    }

    inline int off_time_type() const { return off_time_type_; }

    inline int on_time_type() const { return on_time_type_; }

    void attach_slide(SlideType slide_type);

    bool has_slide_to_note() const;
    bool has_slide_from_note() const;

    inline SlideType slide_to_type() const { return slide_to_type_; }

    inline SlideType slide_from_type() const { return slide_from_type_; }

    void set_parentheses_mode_impl(const ParenthesesMode &v, bool add_to_linked = true, bool generated = false);

    const NoteParenthesisInfo *parenthesis_info() const;

    inline void set_harmonic(bool val) {
        before_write();
        harmonic_ = val;
    }

    inline bool harmonic() const { return harmonic_; }

    bool is_grace() const;

    bool is_pre_bend_or_dive_start() const;
    bool is_grace_bend_start() const;
    bool is_continuation_of_bend() const;

    bool has_another_straight_above_or_below(bool above) const;

    inline loia::Vec<LineAttachPoint> &line_attach_points() { return mutldata()->line_attach_points; }

    inline loia::Vec<LineAttachPoint> &line_attach_points(rendering::score::LayoutDataStore &store) const {
        return store.mut_data(*this)->line_attach_points;
    }

    inline const loia::Vec<LineAttachPoint> &line_attach_points() const { return ldata()->line_attach_points; }

    inline void add_start_line_attach_point(PointF point, const EngravingItem *line) { add_line_attach_point(point, line, true); }

    inline void add_start_line_attach_point(PointF point, const EngravingItem *line, rendering::score::LayoutDataStore &store) const {
        add_line_attach_point(point, line, true, store);
    }

    inline void add_end_line_attach_point(PointF point, const EngravingItem *line) { add_line_attach_point(point, line, false); }

    inline void add_end_line_attach_point(PointF point, const EngravingItem *line, rendering::score::LayoutDataStore &store) const {
        add_line_attach_point(point, line, false, store);
    }

    PointF pos_in_staff_coordinates() const;

    inline bool is_trill_cue_note() const { return is_trill_cue_note_; }

    void set_is_trill_cue_note(bool v);

    SymId note_head() const;
    // Source symbol for an explicit direction, without reading display caches.
    SymId note_head(int direction) const;
    bool is_note_name() const;

    void update_fretting_for_ties_and_bends();
    bool should_hide_fret() const;
    bool should_force_show_fret() const;

    void set_visible_impl(bool v);

    inline bool override_bend_visibility_rules() const { return override_bend_visibility_rules_; }

    inline void set_override_bend_visibility_rules(bool v) {
        before_write();
        override_bend_visibility_rules_ = v;
    }

    inline bool hide_generated_parens() const { return hide_generated_parens_; }

    // Chord-level parentheses are rebuilt once after editing the whole note group.
    inline bool has_parentheses_flag() const { return has_parens_; }

    inline void set_parentheses_flag(bool value) {
        before_write();
        has_parens_ = value;
    }

    inline void set_hide_generated_parens(bool v) {
        before_write();
        hide_generated_parens_ = v;
    }

    inline TieJumpPointList *tie_jump_points() { return &jump_points_; }

    inline const TieJumpPointList *tie_jump_points() const { return &jump_points_; }

    bool is_exact_unison(const Note *other) const;

    struct LayoutData : public EngravingItem::LayoutData {
        loia::String fret_string;
        loia::Vec<LineAttachPoint> line_attach_points;
        loia::Vec<NoteDotData> dots;
        // Jianpu display derived from pitch and key during layout; the note itself stays unchanged.
        static constexpr double jianpu_accidental_mag = 0.7;

        struct JianpuData {
            loia::String jianpu_digit;
            loia::String jianpu_accidental;
            // Measured with the fonts that draw them, in note coordinates. Drawing, beams,
            // dots and chord stacking anchor on the digit box; the ink box, which is the bbox,
            // adds the drawn digit and accidental, which a large font or an accidental can
            // take outside the digit box.
            RectF jianpu_digit_box;
            PointF jianpu_digit_baseline;
            PointF jianpu_accidental_baseline;
            RectF jianpu_accidental_box;
            RectF jianpu_ink_box;
            loia::Vec<JianpuOctaveDotData> jianpu_octave_dots;
        };

        ColdField<JianpuData> jianpu;
        bool dots_hidden = false;
        DirectionV dot_position = DirectionV::AUTO;
        loia::Optional<bool> visible;
        loia::Optional<bool> ghost;
        ld_field<bool> use_tablature = {"[Note] useTablature", false};
        ld_field<SymId> cached_notehead_sym = {"[Note] cachedNoteheadSym",
                                               SymId::NO_SYM};                      // use in draw to avoid recomputing at every update
        ld_field<SymId> cached_sym_null = {"[Note] cachedSymNull", SymId::NO_SYM};  // additional symbol for some transparent notehead
        ld_field<bool> mirror = {"[Note] mirror", false};                           // True if note is mirrored at stem.
        ld_field<bool> has_generated_parens = {"[Note] hasGeneratedParens", false}; // Should generated parens be created
        int layout_line = ::engrave::score::invalid_line;
    };
    DECLARE_LAYOUTDATA_METHODS(Note)

private:

    friend struct TxAccess;
    friend struct CloneDispatch;
    friend struct Factory;
    Note(DummyParentOr<Chord> ch);
    Note(const Note &, Note *link_source = nullptr);

    void add_spanner(Spanner *);
    void remove_spanner(Spanner *);
    int concert_pitch_idx() const;
    loia::Optional<int> compute_rel_line(int abs_line) const;
    void update_rel_line(int abs_line, bool undoable);

    static loia::Vec<Note *> find_tied_notes(Note *start_note, bool follow_partial_ties = true);

    void get_note_list_for_dots(loia::Vec<Note *> &top_down_notes, loia::Vec<Note *> &bottom_up_notes, loia::Vec<int> &anchored_dots);

    void add_line_attach_point(PointF point, const EngravingItem *line, bool start);
    void add_line_attach_point(PointF point, const EngravingItem *line, bool start, rendering::score::LayoutDataStore &store) const;

    engrave::base::mpe::NoteAttack attack_ = engrave::base::mpe::NoteAttack::NORMAL;

    bool is_trill_cue_note_ = false;

    bool hidden_ = false;        // marks this note as the hidden one if there are
                                 // overlapping notes; hidden notes are not played
                                 // and heads + accidentals are not shown
    bool fret_conflict_ = false; // used by TAB staves to mark a fretting conflict:
                                 // two or more notes on the same string
    bool is_small_ = false;
    bool play_ = true;   // note is not played if false
    bool fixed_ = false; // for slash notation

    bool override_bend_visibility_rules_ = false;

    bool harmonic_ = false;
    bool implicit_event_ = true;
    bool has_parens_ = false;
    bool hide_generated_parens_ = false;

    SlideType slide_to_type_ = SlideType::UNDEFINED;
    SlideType slide_from_type_ = SlideType::UNDEFINED;

    DirectionH user_mirror_ = DirectionH::AUTO;       ///< user override of mirror
    DirectionV user_dot_position_ = DirectionV::AUTO; ///< user override of dot position

    NoteHeadScheme head_scheme_ = NoteHeadScheme::HEAD_AUTO;
    NoteHeadGroup head_group_ = NoteHeadGroup::HEAD_INVALID;
    NoteHeadType head_type_ = NoteHeadType::HEAD_AUTO;

    DisplayFretOption display_fret_ = DisplayFretOption::NO_HARMONIC;
    VeloType velo_type_ = VeloType::USER_VAL;

    int off_time_type_ = 0; // compatibility only 1 - user(absolute), 2 - offset (%)
    int on_time_type_ = 0;  // compatibility only 1 - user, 2 - offset

    int subchannel_ = 0;                        // articulation
    int line_ = ::engrave::score::invalid_line; // y-Position; 0 - top line.
    int fret_ = -1;                             // for tablature view
    float harmonic_fret_ = -1.0;
    int harmonic_pitch_offset_ = 0;
    int string_ = -1;
    int tpc_[2] = {Tpc::TPC_INVALID, Tpc::TPC_INVALID}; // tonal pitch class  (concert/transposing)
    int pitch_ = 0;                                     // Note pitch as midi value (0 - 127).
    double cent_offset_ = 0.0;                          // Pitch offset in cents (100 cents = 1 semitone)

    int user_velocity_ = 0; // velocity user offset in percent, or absolute velocity for this note
    int fixed_line_ = 0;    // fixed line number if _fixed == true
    double tuning_ = 0.0;   // pitch offset in cent, playable only by internal synthesizer

    AccidentalId accidental_{};

    TieId tie_for_{};
    TieId tie_back_{};

    loia::Vec<ItemId> el_; // fingering, other text, symbols or images
    NoteEventList play_events_;
    loia::Vec<SpannerId> spanner_for_;
    loia::Vec<SpannerId> spanner_back_;

    TieJumpPointList jump_points_{this};
};

static_assert(sizeof(Note) <= 368 && sizeof(Chord) <= 432 && sizeof(Rest) <= 248);
#ifndef MUE_ENABLE_ENGRAVING_LD_ACCESS
static_assert(sizeof(Note::LayoutData) <= 272 && sizeof(Chord::LayoutData) <= 488);
static_assert(sizeof(Rest::LayoutData) <= 320 && sizeof(ChordRest::LayoutData) <= 208);
#endif

inline Note *to_note(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_note());
    return static_cast<Note *>(e);
}

inline const Note *to_note(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_note());
    return static_cast<const Note *>(e);
}

// Visits every note-owned spanner anchored to `note` once across a score:
// at its start note (`spanner_for`), or at its end note (`spanner_back`) when its
// start note is absent from this score (e.g. an incoming-only line in an excerpt).
template <typename Fn>
void for_each_note_owned_spanner(const Note &note, Fn &&fn) {
    const auto is_owned = [](const Spanner *sp) noexcept {
        return sp && (sp->is_glissando() || sp->is_guitar_bend() || sp->is_note_line());
    };
    for (Spanner *sp : note.spanner_for()) {
        if (!is_owned(sp)) continue;
        if constexpr (loia::SameAs<decltype(fn(*sp)), bool>) {
            if (!fn(*sp)) return;
        } else {
            fn(*sp);
        }
    }
    for (Spanner *sp : note.spanner_back()) {
        if (!is_owned(sp)) continue;
        const EngravingItem *start = sp->start_element();
        if (start && start->score() == note.score()) continue;
        if constexpr (loia::SameAs<decltype(fn(*sp)), bool>) {
            if (!fn(*sp)) return;
        } else {
            fn(*sp);
        }
    }
}
} // namespace engrave::score

export namespace engrave::score {
//---------------------------------------------------------
//    @@ DeadSlapped
///     This class implements a dead slapped element.
//---------------------------------------------------------

struct DeadSlapped : EngravingItem {
    DeadSlapped(const DeadSlapped &) = default;

    friend struct TxTraits<DeadSlapped>;
protected:
    DeadSlapped(DeadSlapped &&) noexcept = default;

private:
    DECLARE_CLASSOF(ElementType::DEAD_SLAPPED)

public:

    inline ~DeadSlapped() {}

    struct LayoutData : public EngravingItem::LayoutData {
        engrave::base::draw::PainterPath path1;
        engrave::base::draw::PainterPath path2;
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
} // namespace engrave::score
