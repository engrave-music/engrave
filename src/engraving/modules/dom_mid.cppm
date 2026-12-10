module;
#include <loia/macros/assert.h>

#include "engraving/macros.h"
#include "muse/macros/global.h"

export module engrave.engraving.dom:mid;

import loia;
import muse.global;
import muse.draw;
import muse.mpe;
import engrave.engraving.types;
import :infra;
import :base;

// --- src/engraving/dom/accidental.h ---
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
struct Note;

// NOTE: keep this in sync with accList array in accidentals.cpp
enum class AccidentalType : unsigned char {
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

enum class AccidentalBracket : char {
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

    inline void set_role(AccidentalRole r) { role_ = r; }

    inline AccidentalRole role() const { return role_; }

    inline AccidentalBracket bracket() const { return bracket_; }

    inline void set_bracket(AccidentalBracket val) { bracket_ = val; }

    bool parent_note_has_parentheses() const;

    inline bool is_small() const { return is_small_; }

    inline void set_small(bool val) { is_small_ = val; }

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
        ld_field<loia::Vec<Accidental *>> octaves = {"[Accidental] octaves", loia::Vec<Accidental *>{}};
        ld_field<loia::Vec<Accidental *>> seconds = {"[Accidental] seconds", loia::Vec<Accidental *>{}};

        inline bool is_valid() const { return EngravingItem::LayoutData::is_valid() && !syms.empty(); }
    };
    DECLARE_LAYOUTDATA_METHODS(Accidental)

    inline int stacking_order_offset() const { return stacking_order_offset_; }

    inline void set_stacking_order_offset(int v) { stacking_order_offset_ = v; }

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
} // namespace mu::engraving

// --- src/engraving/dom/arpeggio.h ---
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

// --- src/engraving/dom/articulation.h ---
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

struct ChordRest;
struct Measure;
struct Page;
struct Segment;
struct System;

//---------------------------------------------------------
//   ArticulationInfo
//    gives infos about note attributes
//---------------------------------------------------------

enum class ArticulationCategory : unsigned char {
    NONE = 0x0,
    DOUBLE = 0x1,
    TENUTO = 0x2,
    STACCATO = 0x4,
    ACCENT = 0x8,
    MARCATO = 0x10,
    LUTE_FINGERING = 0x20,
    LAISSEZ_VIB = 0x40,
    HANDBELLS = 0x80,
};
DECLARE_FLAGS(ArticulationCategories, ArticulationCategory)
DECLARE_OPERATORS_FOR_FLAGS(ArticulationCategories)

enum class ArticulationAnchor : char {
    TOP,    // attribute is always placed at top
    BOTTOM, // attribute is placed at bottom
    AUTO,   // anchor depends on chord direction, away from stem
};

enum class ArticulationStemSideAlign : char {
    // horizontal align for stem-side articulation layout
    STEM,     // attribute is placed directly over the stem
    NOTEHEAD, // attribute is centered on the notehead
    AVERAGE,  // attribute is placed at the average of stem pos and notehead center
};

// flags:
enum class ArticulationShowIn : char { PITCHED_STAFF = 1, TABLATURE = 2 };

constexpr ArticulationShowIn operator|(ArticulationShowIn a1, ArticulationShowIn a2) {
    return static_cast<ArticulationShowIn>(static_cast<unsigned char>(a1) | static_cast<unsigned char>(a2));
}

constexpr bool operator&(ArticulationShowIn a1, ArticulationShowIn a2) {
    return static_cast<unsigned char>(a1) & static_cast<unsigned char>(a2);
}

enum class ArticulationsUpdateMode : unsigned char { INSERT, REMOVE };

loia::FlatSet<SymId> update_articulations(const loia::FlatSet<SymId> &articulation_symbol_ids, SymId articulation_symbol_id,
                                          ArticulationsUpdateMode update_mode = ArticulationsUpdateMode::INSERT);
loia::FlatSet<SymId> split_articulations(const loia::FlatSet<SymId> &articulation_symbol_ids);
loia::FlatSet<SymId> join_articulations(const loia::FlatSet<SymId> &articulation_symbol_ids);
loia::FlatSet<SymId> flip_articulations(const loia::FlatSet<SymId> &articulation_symbol_ids, PlacementV placement);

//---------------------------------------------------------
//   @@ Articulation
///    articulation marks
//---------------------------------------------------------

struct Articulation : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::ARTICULATION)

public:
    Articulation(const Articulation &);
    ~Articulation();
    Articulation &operator=(const Articulation &) = delete;

    double mag_impl() const;

    inline SymId sym_id() const { return sym_id_; }

    void set_sym_id(SymId id);
    int canonical_subtype() const;

    void set_text_type(ArticulationTextType text_type);

    inline ArticulationTextType text_type() const { return text_type_; }

    void set_visible_impl(bool f);

    loia::String articulation_name() const; // type-name of articulation; used for midi rendering
    static loia::String sym_id2_articulation_name(SymId sym_id);

    bool layout_close_to_note() const;

    bool is_hidden_on_tab_staff() const;

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;
    void reset_property_impl(Pid id);
    Sid get_property_style_impl(Pid id) const;

    inline void set_direction(DirectionV d) { direction_ = d; }

    inline DirectionV direction() const { return direction_; }

    ChordRest *chord_rest() const;
    Segment *segment() const;
    Measure *measure() const;
    System *system() const;
    Page *page() const;

    inline ArticulationAnchor anchor() const { return anchor_; }

    inline void set_anchor(ArticulationAnchor v) { anchor_ = v; }

    inline OrnamentStyle ornament_style() const { return ornament_style_; }

    inline void set_ornament_style(OrnamentStyle val) { ornament_style_ = val; }

    inline bool play_articulation() const { return play_articulation_; }

    inline void set_play_articulation(bool val) { play_articulation_ = val; }

    inline loia::String channel_name() const { return channel_name_; }

    inline void set_channel_name(const loia::String &s) { channel_name_ = s; }

    inline bool is_double() const { return categories_ & ArticulationCategory::DOUBLE; }

    inline bool is_tenuto() const { return categories_ & ArticulationCategory::TENUTO; }

    inline bool is_staccato() const { return categories_ & ArticulationCategory::STACCATO; }

    inline bool is_accent() const { return categories_ & ArticulationCategory::ACCENT; }

    inline bool is_marcato() const { return categories_ & ArticulationCategory::MARCATO; }

    inline bool is_lute_fingering() const { return categories_ & ArticulationCategory::LUTE_FINGERING; }

    inline bool is_laissez_vib() const { return categories_ & ArticulationCategory::LAISSEZ_VIB; }

    inline bool is_handbells_articulation() const { return categories_ & ArticulationCategory::HANDBELLS; }

    bool is_basic_articulation() const;

    void style_changed_impl();

    bool is_on_cross_beam_side() const;

    staff_idx_t v_staff_idx_impl() const;

    struct LayoutData : public EngravingItem::LayoutData {
        ~LayoutData();
        ld_field<bool> up = {"[Articulation] up", true};
        ld_field<SymId> sym_id = {"[Articulation] symId", SymId::NO_SYM};
        Text *text = nullptr;

        inline void reset() {
            EngravingItem::LayoutData::reset();
            up.reset();
            sym_id.reset();
        }

        double optical_center() const;
    };
    DECLARE_LAYOUTDATA_METHODS(Articulation)

    inline Text *text() const { return is_layout_data_current() ? ldata()->text : nullptr; }

    inline void set_text(Text *t) { mutldata()->text = t; }

    void set_up(bool val);

    inline bool up() const {
        return is_layout_data_current() && ldata()->up.has_value() ? ldata()->up.value() : direction_ != DirectionV::DOWN;
    }

protected:
    friend struct mu::engraving::Factory;
    Articulation(DummyParentOr<ChordRest> parent, ElementType type = ElementType::ARTICULATION);
    Articulation(ElementType type, const Articulation &);

private:

    void setup_show_on_tab_styles();

    enum class AnchorGroup : unsigned char { ARTICULATION, LUTE_FINGERING, OTHER };
    static AnchorGroup anchor_group(SymId);

    void compute_categories();

    ArticulationCategories categories_ = ArticulationCategory::NONE;

    SymId sym_id_ = SymId::NO_SYM;
    DirectionV direction_ = DirectionV::AUTO;
    loia::String channel_name_;

    ArticulationTextType text_type_ = ArticulationTextType::NO_TEXT;

    ArticulationAnchor anchor_ = ArticulationAnchor::AUTO;

    OrnamentStyle ornament_style_ = OrnamentStyle::DEFAULT; // for use in ornaments such as trill
    bool play_articulation_ = true;

    loia::Pair<Sid, Sid> show_on_tab_styles_ = {Sid::NOSTYLE, Sid::NOSTYLE};
};

inline Articulation *to_articulation(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_articulation_family());
    return static_cast<Articulation *>(e);
}

inline const Articulation *to_articulation(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_articulation_family());
    return static_cast<const Articulation *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/beam.h ---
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
struct ChordRest;
struct Factory;
struct Skyline;
struct System;

struct TremAnchor {
    ChordId chord1{};
    double y1 = 0.;
    double y2 = 0.;
};

//---------------------------------------------------------
//   @@ Beam
//---------------------------------------------------------

struct Beam final : BeamBase {
private:
    DECLARE_CLASSOF(ElementType::BEAM)

public:
    AuthoredOverrideTable authored_overrides;

    ~Beam();

    inline void clear_dom_links_for_rollback() noexcept {
        elements_.clear();
        tab_ = nullptr;
        EngravingItem::clear_dom_links_for_rollback();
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
    Staff *visual_staff() const;
    double visual_spatium() const;

    loia::SmallVec<ChordRest *, 8> elements() const;

    inline const loia::Vec<ChordRestId> &element_ids() const noexcept { return elements_; }

    void remove_element_id(ChordRestId id);

    inline void clear() { elements_.clear(); }

    bool empty() const;

    loia::SmallVec<ChordRest *, 8> rendered_elements() const;
    loia::Vec<ChordRest *> &rendered_elements();
    void add_rendered(ChordRest *cr);
    void remove_rendered(ChordRest *cr);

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

    inline void set_grow_left(double val) { grow_left_ = val; }

    inline void set_grow_right(double val) { grow_right_ = val; }

    PairF beam_pos() const;
    void set_beam_pos(const PairF &bp);

    inline double beam_dist() const { return beam_dist_; }

    inline void set_beam_dist(double d) { beam_dist_ = d; }

    inline double beam_width() const { return beam_width_; }

    inline void set_beam_width(double w) { beam_width_ = w; }

    inline int beam_spacing() const { return beam_spacing_; }

    inline void set_beam_spacing(int val) { beam_spacing_ = val; }

    inline bool no_slope() const { return no_slope_; }

    void set_no_slope(bool b);

    inline double slope() const { return slope_; }

    void compute_and_set_slope();

    inline void set_slope(double val) { slope_ = val; }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid id) const;

    inline void set_is_grace(bool val) { is_grace_ = val; }

    inline bool is_grace() const { return is_grace_; }

    inline bool cross() const { return cross_; }

    inline void set_cross(bool val) { cross_ = val; }

    inline bool full_cross() const { return full_cross_; }

    inline void set_full_cross(bool v) { full_cross_ = v; }

    inline int min_cr_move_impl() const { return min_cr_move_; }

    inline void set_min_move(int val) { min_cr_move_ = val; }

    inline int max_cr_move_impl() const { return max_cr_move_; }

    inline void set_max_move(int val) { max_cr_move_ = val; }

    void add_skyline(Skyline &);

    void trigger_layout_impl() const;

    bool has_all_rests();

    inline const loia::Vec<TremAnchor> &trem_anchors() const { return trem_anchors_; }

    inline loia::Vec<TremAnchor> &trem_anchors() { return trem_anchors_; }

    inline const loia::Vec<BeamFragment *> &beam_fragments() const { return ldata()->fragments; }

    inline loia::Vec<BeamFragment *> &beam_fragments() { return mutldata()->fragments; }

    inline void add_beam_fragment(BeamFragment *f) { mutldata()->fragments.push_back(f); }

    struct LayoutData : BeamBase::LayoutData {
        ~LayoutData();
        loia::Vec<BeamFragment *> fragments;
        loia::Optional<loia::Vec<ChordRest *>> members;
        loia::Optional<staff_idx_t> visual_staff_idx;
    };
    DECLARE_LAYOUTDATA_METHODS(Beam)

    void clear_beam_segments_impl();

    inline const StaffType *tab() const { return tab_; }

    inline void set_tab(const StaffType *t) { tab_ = t; }

    inline bool is_beside_tab_staff() const { return is_beside_tab_staff_; }

    inline void set_is_beside_tab_staff(bool val) { is_beside_tab_staff_ = val; }

    inline const loia::Vec<NotePosition> &note_positions() const { return note_positions_; }

    inline loia::Vec<NotePosition> &note_positions() { return note_positions_; }

    const Chord *find_chord_with_custom_stem_direction() const;

    const BeamSegment *top_level_segment_for_element(const ChordRest *element) const;

private:

    friend struct CheckpointAccess;
    friend struct Factory;
    friend struct CloneDispatch;
    friend struct BeamSegment;
    Beam(Score *parent);
    Beam(const Beam &);

    static constexpr loia::Array max_slopes = {0, 1, 2, 3, 4, 5, 6, 7};

    void add_chord_rest(ChordRest *a);
    void remove_chord_rest(ChordRest *a);

    loia::Vec<ChordRestId> elements_; // must be sorted by tick

    bool is_grace_ = false;
    bool cross_ = false;
    bool full_cross_ = false;

    double grow_left_ = 1.0; // define "feather" beams
    double grow_right_ = 1.0;
    double beam_dist_ = 0.0;
    int beam_spacing_ = 3;    // how far apart beams are spaced in quarter spaces
    double beam_width_ = 0.0; // how wide each beam is

    // for tabs
    bool is_beside_tab_staff_ = false;
    const StaffType *tab_ = nullptr;

    int min_cr_move_ = 0; // set in layout1()
    int max_cr_move_ = 0;
    int cross_beam_pos_ = 0;

    bool no_slope_ = false;
    real_t slope_ = 0.0;

    loia::Vec<NotePosition> note_positions_;
    loia::Vec<TremAnchor> trem_anchors_;
};

inline Beam *to_beam(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_beam());
    return static_cast<Beam *>(e);
}

inline const Beam *to_beam(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_beam());
    return static_cast<const Beam *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/bracketitem.h ---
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
//   BracketItem
//---------------------------------------------------------

struct BracketItem final : EngravingItem {

public:
    PropertyValue get_property_impl(Pid) const;
    bool set_property_impl(Pid, const PropertyValue &);
    PropertyValue property_default_impl(Pid id) const;

    inline loia::usize bracket_span() const { return bracket_span_; }

    inline BracketType bracket_type() const { return bracket_type_; }

    inline void set_bracket_span(loia::usize v) { bracket_span_ = v; }

    inline void set_bracket_type(BracketType v) { bracket_type_ = v; }

    inline staff_idx_t start_staff_idx() const { return start_staff_idx_; }

    inline void set_start_staff_idx(staff_idx_t staff_idx) { start_staff_idx_ = staff_idx; }

    Staff *start_staff() const;

    inline loia::usize column() const { return column_; }

    inline void set_column(loia::usize v) { column_ = v; }

    inline StaffLabel &label() { return name_; }

    inline const StaffLabel &label() const { return name_; }

    inline const loia::String &long_name() const { return name_.long_name(); }

    inline const loia::String &short_name() const { return name_.short_name(); }

    inline bool show_text() const { return show_text_; }

    inline bool show_bracket() const { return show_bracket_; }

    bool intersects(const BracketItem *other) const;
    bool intersects(staff_idx_t first, staff_idx_t last) const;

private:

    friend struct Factory;

    BracketItem(DummyParentOr<EngravingItem> parent);
    BracketItem(DummyParentOr<EngravingItem> parent, BracketType bracket_type, loia::usize span);

    BracketType bracket_type_ = BracketType::NO_BRACKET;
    loia::usize column_ = 0;
    loia::usize bracket_span_ = 0;
    staff_idx_t start_staff_idx_ = muse::nidx;

    StaffLabel name_ = StaffLabel(loia::String("GROUP"), loia::String("GR."));
    bool show_text_ = true;
    bool show_bracket_ = true;
};

inline BracketItem *to_bracket_item(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_bracket_item());
    return static_cast<BracketItem *>(e);
}

inline const BracketItem *to_bracket_item(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_bracket_item());
    return static_cast<const BracketItem *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/clef.h ---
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
 Definition of classes Clef
*/

export namespace mu::engraving {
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

// --- src/engraving/dom/instrumentname.h ---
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
enum class InstrumentNameType : char { LONG, SHORT };
enum class InstrumentNameRole : char { STAFF, SHARED_STAFF, PART, GROUP };

struct System;
struct SysStaff;

//---------------------------------------------------------
//   InstrumentName
//---------------------------------------------------------

struct InstrumentName final : TextBase {
private:
    DECLARE_CLASSOF(ElementType::INSTRUMENT_NAME)

public:
    InstrumentName(DummyParentOr<System>);

    inline InstrumentNameType instrument_name_type() const { return instrument_name_type_; }

    void set_instrument_name_type(InstrumentNameType v);

    inline InstrumentNameRole instrument_name_role() const { return instrument_name_role_; }

    inline void set_instrument_name_role(InstrumentNameRole v) { instrument_name_role_ = v; }

    System *system() const;

    inline SysStaff *sys_staff() const { return sys_staff_; }

    inline void set_sys_staff(SysStaff *s) { sys_staff_ = s; }

    double largest_staff_spatium() const;

    bool set_property_impl(Pid property_id, const PropertyValue &);

    staff_idx_t effective_staff_idx_impl() const;

    struct LayoutData : public TextBase::LayoutData {
    public:
        inline int column() const { return column_; }

        inline void set_column(int v) { column_ = v; }

        inline staff_idx_t end_idx_of_group() const { return end_idx_of_group_; }

        inline void set_end_idx_of_group(staff_idx_t v) { end_idx_of_group_ = v; }

    private:
        int column_ = 0;
        staff_idx_t end_idx_of_group_ = muse::nidx; // one-after last spanned staff (for GROUP types)
    };
    DECLARE_LAYOUTDATA_METHODS(InstrumentName)

private:

    InstrumentNameType instrument_name_type_ = InstrumentNameType::LONG;
    InstrumentNameRole instrument_name_role_ = InstrumentNameRole::PART;
    SysStaff *sys_staff_ = nullptr;
};

inline InstrumentName *to_instrument_name(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_instrument_name());
    return static_cast<InstrumentName *>(e);
}

inline const InstrumentName *to_instrument_name(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_instrument_name());
    return static_cast<const InstrumentName *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/line.h ---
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
struct SLine;
struct System;

struct LineSegmentDataBase {
    System *system = nullptr;
    SpannerSegmentType segment_type = SpannerSegmentType::SINGLE;
    loia::u32 authored_ordinal = 0;
    PointF pos;
    PointF offset;
    PointF p2;
    PointF offset2;
    Shape shape;
    RectF bbox;
    double mag = 1.0;
    Color color;
    Spatium min_distance = 0.5_sp;
    PlacementV placement = PlacementV::ABOVE;
    track_idx_t track = muse::nidx;
    int z = 0;
    bool visible = true;
    bool autoplace = true;
    bool skip_draw = false;
    bool system_flag = false;
    bool size_spatium_dependent = true;
    bool on_staff = true;

    inline PointF pos2() const noexcept { return p2 + offset2; }

    inline PointF effective_pos() const noexcept { return pos + offset; }

    inline staff_idx_t staff_idx() const noexcept { return track2staff(track); }

    inline bool is_single_type() const noexcept { return segment_type == SpannerSegmentType::SINGLE; }

    inline bool is_begin_type() const noexcept { return segment_type == SpannerSegmentType::BEGIN; }

    inline bool is_single_begin_type() const noexcept { return is_single_type() || is_begin_type(); }

    inline bool is_single_end_type() const noexcept { return is_single_type() || is_end_type(); }

    inline bool is_middle_type() const noexcept { return segment_type == SpannerSegmentType::MIDDLE; }

    inline bool is_end_type() const noexcept { return segment_type == SpannerSegmentType::END; }

    inline bool add_to_skyline() const noexcept { return visible && autoplace && !skip_draw; }

    double mag_s(const Score *score) const noexcept;
    staff_idx_t effective_staff_idx(const SLine *owner) const;
    PointF page_pos(const SLine *owner = nullptr) const;
};

struct SymbolLineSegmentData : LineSegmentDataBase {
    SymIdList symbols;
};

void fill_symbol_line(SymbolLineSegmentData &seg, const Score *score, SymId start, SymId fill);
void fill_symbol_line(SymbolLineSegmentData &seg, const Score *score, SymId start, SymId fill, SymId end);

///    Base class for Hairpin, Trill and TextLine

struct SLine : Spanner {

public:
    SLine(const ElementType &type, EngravingObject *parent, ElementFlags = ElementFlag::NOTHING);
    SLine(const SLine &);

protected:
    SLine(ElementType type, const SLine &);

public:

    void set_len(double l);

    inline bool diagonal() const { return diagonal_; }

    inline void set_diagonal(bool v) { diagonal_ = v; }

    inline Spatium line_width() const { return line_width_; }

    inline Color line_color() const { return line_color_; }

    inline LineType line_style() const { return line_style_; }

    inline void set_line_width(const Spatium &v) { line_width_ = v; }

    inline void set_line_color(const Color &v) { line_color_ = v; }

    inline void set_line_style(LineType v) { line_style_ = v; }

    inline double dash_line_len() const { return dash_line_len_; }

    inline void set_dash_line_len(double val) { dash_line_len_ = val; }

    inline double dash_gap_len() const { return dash_gap_len_; }

    inline void set_dash_gap_len(double val) { dash_gap_len_ = val; }

    loia::usize value_line_segment_count() const;
    LineSegmentDataBase *value_line_segment_at(loia::usize idx);
    const LineSegmentDataBase *value_line_segment_at(loia::usize idx) const;
    loia::usize raw_value_line_segment_count() const;
    LineSegmentDataBase *raw_value_line_segment_at(loia::usize idx);
    const LineSegmentDataBase *raw_value_line_segment_at(loia::usize idx) const;
    LineSegmentDataBase *front_value_line_segment();
    const LineSegmentDataBase *front_value_line_segment() const;
    LineSegmentDataBase *back_value_line_segment();
    const LineSegmentDataBase *back_value_line_segment() const;
    void move_value_line_segment_to_system(loia::u32 seg_idx, System *s);
    loia::u32 get_next_value_line_segment(System *system);
    void fixup_value_line_segments(loia::u32 target_number);
    void erase_value_line_segments();
    void erase_detached_value_line_segments();
    void sort_value_line_segments_by_system();

    PropertyValue get_property_impl(Pid id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid id) const;

    PointF line_pos(Grip grip, System **system) const;
    PointF line_pos_impl(Grip grip, System **system) const;

    void move_start(Fraction tick_diff);
    void move_end(Fraction tick_diff);

    static Note *guess_final_note(Note *start_note);

private:
    Spatium line_width_;
    Color line_color_;
    LineType line_style_ = LineType::SOLID;
    double dash_line_len_ = 5.0;
    double dash_gap_len_ = 5.0;
    bool diagonal_ = false;
};

inline SLine *to_s_line(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_s_line());
    return static_cast<SLine *>(e);
}

inline const SLine *to_s_line(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_s_line());
    return static_cast<const SLine *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/measurenumberbase.h ---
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
//   MeasureNumberBase
///   The basic element making measure numbers.
///   Reimplemented by MMRestRange
//---------------------------------------------------------

struct MeasureNumberBase : TextBase {
public:
    MeasureNumberBase(const ElementType &type, DummyParentOr<Measure> parent, TextStyleType = TextStyleType::DEFAULT);
    MeasureNumberBase(const MeasureNumberBase &other);

    inline Measure *measure() const { return to_measure(ownership_parent()); }
};
} // namespace mu::engraving

// --- src/engraving/dom/parenthesis.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2024 MuseScore Limited and others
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
struct ParenthesisData {
    muse::draw::PainterPath path;
    Shape shape;
    PointF pos;
    PointF offset;
    Color color;
    track_idx_t track = muse::nidx;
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
        ld_field<muse::draw::PainterPath> path = "[Parenthesis] path";
        ld_field<double> start_y = {"[Parenthesis] startY", 0.0};
        ld_field<double> height = {"[Parenthesis] height", 0.0};
        ld_field<double> mid_point_thickness = {"[Parenthesis] midPointThickness", 0.0};
        ld_field<double> end_point_thickness = {"[Parenthesis] endPointThickness", ::mu::engraving::Parenthesis::parenthesis_end_width};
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
} // namespace mu::engraving

// --- src/engraving/dom/rest.h ---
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

struct RestVerticalClearance {
public:

    inline void reset() {
        above_ = 1000; // arbitrary high value
        below_ = 1000; // arbitrary high value
        locked_ = false;
    }

    inline int above() const { return above_; }

    inline int below() const { return below_; }

    inline void set_above(int v) { above_ = loia::max(loia::min(above_, v), 0); }

    inline void set_below(int v) { below_ = loia::max(loia::min(below_, v), 0); }

    inline bool locked() const { return locked_; }

    inline void set_locked(bool v) { locked_ = v; }

private:
    int above_ = 0.0; // In space units
    int below_ = 0.0; // In space units
    bool locked_ = false;
};

///     This class implements a rest.

struct Rest : ChordRest {
private:
    DECLARE_CLASSOF(ElementType::REST)

public:
    AuthoredOverrideTable authored_overrides;

    ~Rest();

    inline void clear_dom_links_for_rollback() noexcept {
        dead_slapped_ = {};
        ChordRest::clear_dom_links_for_rollback();
    }

    Rest &operator=(const Rest &) = delete;

    EngravingItem *linked_clone_impl();

    double mag_impl() const;
    double intrinsic_mag_impl() const;

    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);
    void set_track_impl(track_idx_t val);

    inline bool is_gap() const { return gap_; }

    inline void set_gap(bool v) { gap_ = v; }

    void add_impl(EngravingItem *);
    void remove_impl(EngravingItem *);

    const NoteDotData *dot(int n) const;
    const loia::Vec<NoteDotData> &dot_list() const;

    inline int dot_line() const { return ldata()->dotline; }

    static int get_dotline(DurationType duration_type);
    bool accent();
    void set_accent(bool flag);

    bool is_whole_rest() const;
    bool is_breve_rest() const;

    DeadSlapped *dead_slapped() const;

    inline DeadSlappedId dead_slapped_id() const noexcept { return dead_slapped_; }

    double up_pos_impl() const;
    double down_pos_impl() const;
    double right_edge_impl() const;
    double center_x() const;
    RectF number_rect() const;

    inline bool align_with_other_rests() const { return align_with_other_rests_; }

    inline void set_align_with_other_rests(bool v) { align_with_other_rests_ = v; }

    void local_spatium_changed_impl(double old_value, double new_value);
    PropertyValue property_default_impl(Pid) const;
    void reset_property_impl(Pid id);
    bool set_property_impl(Pid property_id, const PropertyValue &v);
    PropertyValue get_property_impl(Pid property_id) const;

    bool should_not_be_drawn() const;

    inline RestVerticalClearance &vertical_clearance() { return mutldata()->vertical_clearance; }

    struct LayoutData : public ChordRest::LayoutData {
        int dotline = -1;
        RestVerticalClearance vertical_clearance;
        loia::Vec<NoteDotData> dots;
        loia::Vec<Rest *> merged_rests; // Rests from other voices that may be merged with this
        ld_field<SymId> sym = {"[Rest] sym", SymId::REST_QUARTER};
        // The "0" of a Jianpu rest; its bbox also covers the dots and lines.
        RectF jianpu_digit_box;
    };
    DECLARE_LAYOUTDATA_METHODS(Rest)

    SymId get_symbol(DurationType type, int line, int lines) const;
    double sym_width_no_ledger_lines(LayoutData *ldata) const;

    void set_offset_impl(const PointF &o);

protected:
    friend struct CheckpointAccess;
    friend struct CloneDispatch;
    friend struct PropertyDispatch;

    Rest(const ElementType &type, DummyParentOr<Segment> parent);
    Rest(const ElementType &type, DummyParentOr<Segment> parent, const TDuration &);
    Rest(const Rest &, bool link = false);
    Rest(ElementType type, const Rest &, bool link = false);

    Sid get_property_style_impl(Pid pid) const;

private:

    friend struct Factory;
    Rest(DummyParentOr<Segment> parent);
    Rest(DummyParentOr<Segment> parent, const TDuration &);

    // values calculated by layout:

    bool gap_ = false; // invisible and not selectable for user
    DeadSlappedId dead_slapped_{};

    bool align_with_other_rests_ = true;
};

inline Rest *to_rest(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_rest_family());
    return static_cast<Rest *>(e);
}

inline const Rest *to_rest(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_rest_family());
    return static_cast<const Rest *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/stafftextbase.h ---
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
//   ChannelActions
//---------------------------------------------------------

struct ChannelActions {
    int channel = 0;
    loia::Vec<loia::String> midi_action_names;
};

//---------------------------------------------------------
//   StaffTextBase
//---------------------------------------------------------

struct StaffTextBase : TextBase {

public:
    StaffTextBase(const ElementType &type, DummyParentOr<Segment> parent, TextStyleType tid, ElementFlags = ElementFlag::ON_STAFF);
    StaffTextBase(const StaffTextBase &st);

    void clear();

    Segment *segment() const;

    inline loia::String channel_name(voice_idx_t voice) const { return channel_names_[voice]; }

    inline void set_channel_name(voice_idx_t v, const loia::String &s) { channel_names_[v] = s; }

    inline void set_swing_parameters(int unit, int ratio) {
        swing_parameters_.swing_unit = unit;
        swing_parameters_.swing_ratio = ratio;
    }

    inline const loia::Vec<ChannelActions> &channel_actions() const { return channel_actions_; }

    inline loia::Vec<ChannelActions> &channel_actions() { return channel_actions_; }

    inline const SwingParameters &swing_parameters() const { return swing_parameters_; }

    void clear_aeolus_stops();
    void set_aeolus_stop(int group, int idx, bool val);
    void set_aeolus_stop(int group, int val);
    bool get_aeolus_stop(int group, int idx) const;
    int aeolus_stop(int group) const;

    inline void set_set_aeolus_stops(bool val) { set_aeolus_stops_ = val; }

    inline void set_swing(bool checked) { swing_ = checked; }

    inline void set_capo(int fret_id) { capo_ = fret_id; }

    inline bool set_aeolus_stops() const { return set_aeolus_stops_; }

    inline bool swing() const { return swing_; }

    inline int capo() const { return capo_; }

    void added_impl();
    void removed_impl();

protected:
    StaffTextBase(ElementType type, const StaffTextBase &st);

private:
    loia::String channel_names_[4];
    loia::Vec<ChannelActions> channel_actions_;
    SwingParameters swing_parameters_;
    bool set_aeolus_stops_ = false;
    int aeolus_stops_[4]{0, 0, 0, 0};
    bool swing_ = false;
    int capo_ = 0;
};

inline StaffTextBase *to_staff_text_base(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_staff_text_base());
    return static_cast<StaffTextBase *>(e);
}

inline const StaffTextBase *to_staff_text_base(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_staff_text_base());
    return static_cast<const StaffTextBase *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/systemdivider.h ---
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
struct System;
//---------------------------------------------------------
//   SystemDivider
//---------------------------------------------------------
enum class SystemDividerType : unsigned char { LEFT, RIGHT };

struct SystemDivider final : Symbol {
private:
    DECLARE_CLASSOF(ElementType::SYSTEM_DIVIDER)

public:
    SystemDivider(DummyParentOr<System> parent);
    SystemDivider(const SystemDivider &);
    ~SystemDivider();

    inline void clear_dom_links_for_rollback() noexcept { BSymbol::clear_dom_links_for_rollback(); }

    inline SystemDividerType divider_type() const { return divider_type_; }

    void set_divider_type(SystemDividerType v);

    System *system() const;

    inline loia::Optional<SymId> authored_sym() const { return authored_sym_; }

    inline void set_authored_sym(SymId sym) {
        authored_sym_ = sym;
        set_sym(sym);
    }

    PropertyValue property_default_impl(Pid id) const;

    void style_changed_impl();
    Sid get_property_style_impl(Pid id) const;

    void reset_impl();

private:
    SystemDividerType divider_type_ = SystemDividerType::LEFT;
    loia::Optional<SymId> authored_sym_;
};

inline SystemDivider *to_system_divider(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_system_divider());
    return static_cast<SystemDivider *>(e);
}

inline const SystemDivider *to_system_divider(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_system_divider());
    return static_cast<const SystemDivider *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/text.h ---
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
//   Text
//---------------------------------------------------------

struct Text final : TextBase {
private:
    DECLARE_CLASSOF(ElementType::TEXT)

public:
    Text(DummyParentOr<EngravingItem> parent, TextStyleType tid = TextStyleType::DEFAULT);

    EngravingObject *property_delegate_impl(Pid) const;
    PropertyValue property_default_impl(Pid id) const;
    PropertyValue get_property_impl(Pid id) const;

    static loia::String read_xml_text(XmlReader &r, Score *score);

    inline void set_layout_to_parent_width(bool v) { layout_to_parent_width_ = v; }

    bool has_voice_assignment_properties_impl() const;
    VoiceAssignment voice_assignment() const;

    bool collect_for_drawing_impl() const;
};

inline Text *to_text(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_text());
    return static_cast<Text *>(e);
}

inline const Text *to_text(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_text());
    return static_cast<const Text *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/valuetext.h ---
/* SPDX-License-Identifier: GPL-3.0-only */

export namespace mu::engraving {
struct EngravingItem;
struct Score;

struct ValueTextFontParams {
    const Score *score = nullptr;
    double spatium_scaling = 1.0;
    double mag = 1.0;
    double symbol_scale = 1.0;
    double symbol_size = 18.0;
    bool has_symbol_scale = false;
    bool size_spatium_dependent = true;
};

struct ValueTextData {
    loia::String xml_text;
    loia::Vec<TextBlock> blocks;
    Shape shape;
    RectF bbox;
    RectF frame;
    PointF pos;
    PointF offset;
    Color color;
    Align align;
    AlignH position = AlignH::LEFT;
    loia::String family;
    double font_size = 10.0;
    FontStyle font_style = FontStyle::NORMAL;
    VerticalAlignment valign = VerticalAlignment::ALIGN_NORMAL;
    double symbol_scale = 1.0;
    double symbol_size = 18.0;
    double mag = 1.0;
    double line_spacing_factor = 1.0;
    double text_angle = 0.0;
    FrameType frame_type = FrameType::NO_FRAME;
    Spatium frame_width = 0.0_sp;
    Spatium frame_padding = 0.0_sp;
    Spatium frame_round = 0.0_sp;
    Color frame_fg_color;
    Color frame_bg_color;
    PlacementV placement = PlacementV::ABOVE;
    TextStyleType text_style_type = TextStyleType::DEFAULT;
    ElementType element_type = ElementType::TEXT;
    bool has_symbol_scale = false;
    bool size_spatium_dependent = true;
    bool visible = true;
    bool autoplace = true;
    int z = -1;
    track_idx_t track = muse::nidx;

    inline PointF effective_pos() const noexcept { return pos + offset; }

    inline bool has_frame() const noexcept { return frame_type != FrameType::NO_FRAME; }

    inline bool circle() const noexcept { return frame_type == FrameType::CIRCLE; }

    inline bool rectangle() const noexcept { return frame_type == FrameType::RECTANGLE; }

    inline bool empty() const noexcept { return xml_text.empty(); }

    inline bool place_above() const noexcept { return placement == PlacementV::ABOVE; }

    inline bool place_below() const noexcept { return placement == PlacementV::BELOW; }

    inline bool add_to_skyline() const noexcept { return visible && autoplace; }

    CharFormat base_format() const;
    ValueTextFontParams font_params(const EngravingItem *ctx_owner) const;
    muse::draw::Font base_font(const EngravingItem *ctx_owner) const;
    double resolved_spatium(const EngravingItem *ctx_owner) const;
};

void parse_xml_text_to_blocks(const Score *score, const loia::String &source, const CharFormat &base_format, loia::Vec<TextBlock> &blocks,
                              bool source_only = false);

void layout_text_frame(const muse::draw::Font &base_font, FrameType frame_type, Spatium frame_width, Spatium padding_width,
                       double spatium_value, loia::usize rows, const RectF &content_bbox, RectF &frame_out, RectF &bbox_out);

} // namespace mu::engraving

// --- src/engraving/dom/cleflist.h ---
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
//   ClefList
//---------------------------------------------------------

struct ClefList : loia::FlatMap<int, ClefTypeList> {
public:
    inline ClefList() {}

    ClefTypeList clef(int tick) const;
    void set_clef(int tick, ClefTypeList);
    int next_clef_tick(int tick) const;
    int current_clef_tick(int tick) const;
};
} // namespace mu::engraving

// --- src/engraving/dom/instrument.h ---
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
struct ChannelListener;
struct Drumset;
struct InstrumentTemplate;
struct MasterScore;
struct Part;
struct StringData;
struct Synthesizer;

//---------------------------------------------------------
//   NamedEventList
//---------------------------------------------------------

struct NamedEventList {
    loia::String name;
    loia::String descr;
    loia::Vec<MidiCoreEvent> events;

    inline bool operator==(const NamedEventList &i) const noexcept { return i.name == name && i.events == events; }
};

//---------------------------------------------------------
//   MidiArticulation
//---------------------------------------------------------

struct MidiArticulation {
    loia::String name;
    loia::String descr;
    int velocity = 0;  // velocity change: -100% - +100%
    int gate_time = 0; // gate time change: -100% - +100%

    inline MidiArticulation() {}

    inline MidiArticulation(const loia::String &n, const loia::String &d, int v, int g) : name(n), descr(d), velocity(v), gate_time(g) {}

    bool operator==(const MidiArticulation &i) const noexcept;
};

//---------------------------------------------------------
//   Channel
//---------------------------------------------------------

struct InstrChannel {
    static const char *default_name;
    static const char *harmony_name;
    static const char *palm_mute_name;
    static const int default_color = 0x3399ff;
    static constexpr char default_volume = 100;

    enum class A : char { HBANK, LBANK, PROGRAM, VOLUME, PAN, CHORUS, REVERB, INIT_COUNT };

    enum class Prop : char { VOLUME, PAN, CHORUS, REVERB, NAME, PROGRAM, BANK, COLOR, SYNTI, CHANNEL, USER_BANK_CONTROL };

    loia::Vec<MidiCoreEvent> &init_list() const;

    inline loia::String name() const { return name_; }

    void set_name(const loia::String &value);

    inline loia::String synti() const { return synti_; }

    void set_synti(const loia::String &value);

    inline int color() const { return color_; }

    void set_color(int value);

    inline char volume() const { return volume_; }

    void set_volume(char value);

    inline char pan() const { return pan_; }

    void set_pan(char value);

    inline char chorus() const { return chorus_; }

    void set_chorus(char value);

    inline char reverb() const { return reverb_; }

    void set_reverb(char value);

    inline void add_to_init(const MidiCoreEvent &e) { init_.push_back(e); }

    inline void set_must_update_init(bool arg) { must_update_init_ = arg; }

    inline int program() const { return program_; }

    void set_program(int value);

    inline int bank() const { return bank_; }

    void set_bank(int value);

    inline int channel() const { return channel_; }

    void set_channel(int value);

    // If the bank controller is set by the user or not
    inline bool user_bank_controller() const { return user_bank_controller_; }

    void set_user_bank_controller(bool val);

    inline bool is_harmony_channel() const { return name_ == InstrChannel::harmony_name; }

    loia::Vec<NamedEventList> midi_actions;
    loia::Vec<MidiArticulation> articulation;

    InstrChannel();

    void update_init_list() const;

    inline bool operator==(const InstrChannel &c) const noexcept { return (name_ == c.name_) && (channel_ == c.channel_); }

    void add_listener(ChannelListener *l);
    void remove_listener(ChannelListener *l);

    void switch_expressive(Synthesizer *synth, bool expressive, bool force = false);

    inline void set_notify_about_changed_enabled(bool arg) { notify_about_changed_enabled_ = arg; }

private:
    inline void fire_property_changed(InstrChannel::Prop prop) {
        if (notify_about_changed_enabled_) {
            notifier_.notify(prop);
        }
    }

    Notifier<InstrChannel::Prop> notifier_;
    bool notify_about_changed_enabled_ = true;

    // this are the indexes of controllers which are always present in
    // Channel init EventList (maybe zero)
    loia::String name_;

    int color_ = 0; //rgb

    loia::String synti_;

    char volume_ = 0;
    char pan_ = 0;

    char chorus_ = 0;
    char reverb_ = 0;

    int program_ = 0; // current values as shown in mixer
    int bank_ = 0;    // initialized from "init"
    int channel_ = 0; // mscore channel number, mapped to midi port/channel

    // MuseScore General-specific SND flags:
    //! TODO Needs porting to MU4
    bool user_bank_controller_ = false; // if the user has changed the bank controller as opposed to switchExpressive
    //bool _switchedToExpressive = false;   // if the patch has been automatically switched to an expr variant

    mutable loia::Vec<MidiCoreEvent> init_;
    mutable bool must_update_init_ = true;
};

//---------------------------------------------------------
//   ChannelListener
//---------------------------------------------------------

struct ChannelListener : Listener<InstrChannel::Prop> {
public:
    virtual void property_changed(InstrChannel::Prop property) = 0;

    inline void set_notifier(InstrChannel *ch) {
        Listener::set_notifier(nullptr);
        if (ch) {
            ch->add_listener(this);
        }
    }

private:
    inline void receive(InstrChannel::Prop prop) override { property_changed(prop); }
};

//---------------------------------------------------------
//   PartChannelSettingsLink
//---------------------------------------------------------

struct PartChannelSettingsLink final : private ChannelListener {
    PartChannelSettingsLink() = default;
    PartChannelSettingsLink(InstrChannel *main, InstrChannel *bound, bool excerpt);
    PartChannelSettingsLink(const PartChannelSettingsLink &) = delete;
    PartChannelSettingsLink(PartChannelSettingsLink &&) noexcept;
    PartChannelSettingsLink &operator=(const PartChannelSettingsLink &) = delete;
    PartChannelSettingsLink &operator=(PartChannelSettingsLink &&) noexcept;

    inline InstrChannel *bound_channel() const { return bound_lifetime_.notifier() ? bound_ : nullptr; }

    friend void swap(PartChannelSettingsLink &, PartChannelSettingsLink &) noexcept;

private:

    static void apply_property(InstrChannel::Prop p, const InstrChannel *from, InstrChannel *to);
    void property_changed(InstrChannel::Prop p) override;

    InstrChannel *main_ = nullptr;

    // Either endpoint can be destroyed before a MIDI mapping is rebuilt.
    struct BoundChannelListener : ChannelListener {
        inline void property_changed(InstrChannel::Prop) override {}
    } bound_lifetime_;

    InstrChannel *bound_ = nullptr;
    bool excerpt_ = false;
};

//---------------------------------------------------------
//   Trait
//---------------------------------------------------------

enum class TraitType : unsigned char { UNKNOWN, TUNING, TRANSPOSITION, COURSE };

struct Trait {
    loia::String name;

    TraitType type = TraitType::UNKNOWN;

    bool is_default = false;
    bool is_hidden_on_score = false;

    inline bool is_valid() const { return !name.empty(); }
};

//---------------------------------------------------------
//   Instrument
//---------------------------------------------------------

struct Instrument {
    Instrument(loia::String id = loia::String());
    Instrument(const Instrument &);
    ~Instrument();

    NamedEventList *midi_action(const loia::String &s, int channel) const;
    int channel_idx(const loia::String &s) const;
    double get_velocity_multiplier(const loia::String &name) const;
    void update_gate_time(int *gate_time, const loia::String &name) const;

    loia::String recognize_music_xml_id() const;
    loia::String recognize_id() const;
    int recognize_midi_program() const;

    void operator=(const Instrument &);
    bool operator==(const Instrument &) const;

    bool is_different_instrument(const Instrument &i) const;

    inline const loia::String &id() const { return id_; }

    inline const loia::String &sound_id() const { return sound_id_; }

    inline void set_sound_id(const loia::String &id) { sound_id_ = id; }

    loia::String family() const;
    loia::String group() const;

    inline void set_id(const loia::String &id) { id_ = id; }

    inline void set_min_pitch_p(int v) { min_pitch_p_ = v; }

    inline void set_max_pitch_p(int v) { max_pitch_p_ = v; }

    inline void set_min_pitch_a(int v) { min_pitch_a_ = v; }

    inline void set_max_pitch_a(int v) { max_pitch_a_ = v; }

    inline Interval transpose() const { return transpose_; }

    inline void set_transpose(const Interval &v) { transpose_ = v; }

    inline void set_music_xml_id(const loia::String &music_xml_id) { music_xml_id_ = music_xml_id; }

    void set_drumset(const Drumset *ds);

    inline const Drumset *drumset() const { return drumset_ ? drumset_->get() : nullptr; }

    inline Drumset *drumset() { return drumset_ ? drumset_->get() : nullptr; }

    inline bool use_drumset() const { return use_drumset_; }

    void set_use_drumset(bool val);

    inline void set_amateur_pitch_range(int a, int b) {
        min_pitch_a_ = a;
        max_pitch_a_ = b;
    }

    inline void set_professional_pitch_range(int a, int b) {
        min_pitch_p_ = a;
        max_pitch_p_ = b;
    }

    inline InstrChannel *channel(int idx) { return muse::value(channel_, idx); }

    inline const InstrChannel *channel(int idx) const { return muse::value(channel_, idx); }

    InstrChannel *playback_channel(int idx, MasterScore *);
    const InstrChannel *playback_channel(int idx, const MasterScore *) const;
    loia::usize cleff_type_count() const;
    ClefTypeList clef_type(loia::usize staff_idx) const;
    void set_clef_type(loia::usize staff_idx, const ClefTypeList &c);

    inline const loia::Vec<NamedEventList> &midi_actions() const { return midi_actions_; }

    inline void add_midi_action(const NamedEventList &l) { midi_actions_.push_back(l); }

    inline const loia::Vec<MidiArticulation> &articulation() const { return articulation_; }

    inline void add_midi_articulation(const MidiArticulation &a) { articulation_.push_back(a); }

    inline const loia::Vec<InstrChannel *> &channel() const { return channel_; }

    void append_channel(loia::Box<InstrChannel>);

    void remove_channel(InstrChannel *);

    void clear_channels();

    inline void set_midi_actions(const loia::Vec<NamedEventList> &l) { midi_actions_ = l; }

    inline void set_articulation(const loia::Vec<MidiArticulation> &l) { articulation_ = l; }

    inline const StringData *string_data() const { return &string_data_; }

    inline void set_string_data(const StringData &d) { string_data_.set(d); }

    inline bool has_strings() const { return string_data_.strings() > 0; }

    inline void set_long_name(const loia::String &f) { instrument_label_.set_long_name(f); }

    inline void set_short_name(const loia::String &f) { instrument_label_.set_short_name(f); }

    inline void set_instrument_name(const InstrumentLabel &n) { instrument_label_ = n; }

    inline const loia::String &long_name() const { return instrument_label_.long_name(); }

    inline const loia::String &short_name() const { return instrument_label_.short_name(); }

    inline const InstrumentLabel &instrument_label() const { return instrument_label_; }

    inline InstrumentLabel &instrument_label() { return instrument_label_; }

    inline int number() const { return instrument_label_.number(); }

    inline void set_number(int v) { return instrument_label_.set_number(v); }

    inline const loia::String &transposition() const { return instrument_label_.transposition(); }

    inline void set_transposition(const loia::String &s) { instrument_label_.set_transposition(s); }

    int min_pitch_p() const;
    int max_pitch_p() const;
    int min_pitch_a() const;
    int max_pitch_a() const;
    loia::String music_xml_id() const;

    loia::String track_name() const;
    void set_track_name(const loia::String &s);
    loia::String name_as_xml_text() const;
    loia::String name_as_plain_text() const;
    loia::String abbreviature_as_xml_text() const;
    loia::String abbreviature_as_plain_text() const;
    static Instrument from_template(const InstrumentTemplate *t);

    Trait trait() const;
    void set_trait(const Trait &trait);

    bool is_primary() const;
    void set_is_primary(bool is_primary);

    void update_instrument_id();

    inline bool single_note_dynamics() const { return single_note_dynamics_; }

    inline void set_single_note_dynamics(bool val) { single_note_dynamics_ = val; }

    void set_single_note_dynamics_from_template();
    bool get_single_note_dynamics_from_template() const;
    void switch_expressive(MasterScore *score, Synthesizer *synth, bool expressive, bool force = false);

    bool is_vocal_instrument() const;
    bool is_normally_multi_stave_instrument() const;

    GlissandoStyle glissando_style() const;
    void set_glissando_style(GlissandoStyle style);

private:

    InstrumentLabel instrument_label_;

    loia::String track_name_;
    loia::String id_;
    loia::String sound_id_;

    int min_pitch_a_ = 0;
    int max_pitch_a_ = 0;
    int min_pitch_p_ = 0;
    int max_pitch_p_ = 0;
    Interval transpose_;
    loia::String music_xml_id_;

    bool use_drumset_ = false;
    loia::Optional<loia::Box<Drumset>> drumset_;
    StringData string_data_;

    loia::Vec<NamedEventList> midi_actions_;
    loia::Vec<MidiArticulation> articulation_;
    loia::Vec<InstrChannel *> channel_; // at least one entry
    loia::Vec<ClefTypeList> clef_type_;

    bool single_note_dynamics_ = false;

    Trait trait_;
    bool is_primary_ = false;

    mutable loia::String family_cache_;
    mutable loia::String group_cache_;

    GlissandoStyle glissando_style_ = GlissandoStyle::CHROMATIC;
};

//---------------------------------------------------------
//   InstrumentList
//---------------------------------------------------------

struct InstrumentList : loia::FlatMap<int, Instrument *> {

public:
    inline InstrumentList() {}

    const Instrument *instrument(int tick) const;
    Instrument *instrument(int tick);
    void set_instrument(Instrument *, int tick);
    bool contains(const loia::String &instrument_id) const;

private:

    static Instrument default_instrument;
};
} // namespace mu::engraving

// --- src/engraving/dom/chord.h ---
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
 Definition of classes Chord, HelpLine and NoteList.
*/

export namespace mu::engraving {
struct AccidentalState;
struct Arpeggio;
struct Chord;
struct ChordLine;
struct EngravingFont;
struct Note;
struct NoteEventList;
struct TremoloSingleChord;
struct TremoloTwoChord;

enum class NoteType : unsigned char {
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

enum class PlayEventType : unsigned char {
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

        const Score *score = nullptr;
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

    const Score *score;
    const loia::Vec<ChordId> *source;
    bool after;
    bool filter_unplayable;

    inline Iterator begin() const {
        Iterator it{score, source, 0, after, filter_unplayable};
        it.skip_unmatched();
        return it;
    }

    inline Iterator end() const { return {score, source, source->size(), after, filter_unplayable}; }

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

    inline operator loia::Vec<Chord *>() const {
        loia::Vec<Chord *> res;
        for (Chord *c : *this) {
            res.push_back(c);
        }
        return res;
    }
};

struct GraceNotesGroup : loia::Vec<Chord *> {
public:
    inline explicit GraceNotesGroup(Chord *c = nullptr) noexcept : parent_value(c) {}

    inline Chord *parent() const noexcept { return parent_value; }

    inline PointF pos() const noexcept { return pos_value; }

    void set_pos(double x, double y);

    inline const Shape &shape() const noexcept { return shape_value; }

    inline void set_shape(const Shape &s) { shape_value = s; }

    inline Segment *appended_segment() const noexcept { return appended_segment_value; }

    inline void set_appended_segment(Segment *s) noexcept { appended_segment_value = s; }

    void add_to_shape();

private:
    Chord *parent_value = nullptr;
    Segment *appended_segment_value = nullptr; // the GraceNotesGroup is appended to this segment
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
    loia::SmallVec<Note *, 4> notes(const Score *score) const;

    inline const loia::Vec<NoteId> &note_ids() const noexcept { return notes_; }

    bool contains(const Note *note) const noexcept;

    inline void set_score(Score *s) noexcept { score_ = s; }

    inline Score *score() const noexcept { return score_; }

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
    track_idx_t track = muse::nidx;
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
    track_idx_t track = muse::nidx;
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
    track_idx_t track = muse::nidx;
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
    track_idx_t track = muse::nidx;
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
private:
    DECLARE_CLASSOF(ElementType::CHORD)

public:
    AuthoredOverrideTable authored_overrides;

    ~Chord();
    Chord &operator=(const Chord &) = delete;

    inline void clear_dom_links_for_rollback() noexcept {
        articulations_.clear();
        tremolo_single_chord_ = {};
        tremolo_two_chord_ = {};
        arpeggio_ = {};
        span_arpeggio_ = {};
        grace_notes_.clear();
        notes_.clear();
        starting_spanners_.clear();
        ending_spanners_.clear();
        ChordRest::clear_dom_links_for_rollback();
    }

    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);

    EngravingItem *linked_clone_impl();

    void unlink_tracked_impl();

    void set_score_impl(Score *s);
    double intrinsic_mag_impl() const;
    double mag_impl() const;
    double note_head_width() const;

    void set_color_impl(const Color &c);
    void set_stem_direction(DirectionV d);

    inline DirectionV stem_direction() const { return stem_direction_; }

    Chord *prev() const;
    Chord *next() const;

    using LedgerLineData = ChordLedgerLineData;
    using StemData = ChordStemData;
    using StemSlashData = ChordStemSlashData;
    using HookData = ChordHookData;

    inline const loia::Vec<LedgerLineData> &ledger_lines() const { return ldata()->ledger_lines; }

    void resize_ledger_lines_to(loia::usize new_size);

    inline double default_stem_length() const { return ldata()->default_stem_length; }

    void set_beam_extension(double extension);

    inline DomHandleRange<Note> notes() const noexcept { return DomHandleRange<Note>(score(), notes_.as_span()); }

    inline const loia::Vec<NoteId> &note_ids() const noexcept { return notes_; }

    inline loia::Vec<NoteId> &mut_note_ids() noexcept { return notes_; }

    inline void clear_notes() { notes_.clear(); }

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

    inline void set_stem_user_length(Spatium value) { stem_override_.user_length = value; }

    Arpeggio *arpeggio() const;

    inline ArpeggioId arpeggio_id() const noexcept { return arpeggio_; }

    void set_arpeggio(Arpeggio *a);

    Arpeggio *span_arpeggio() const;

    inline ArpeggioId span_arpeggio_id() const noexcept { return span_arpeggio_; }

    void set_span_arpeggio(Arpeggio *a);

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

    inline bool show_stem_slash() const { return show_stem_slash_; }

    void set_show_stem_slash_in_advance();
    void request_show_stem_slash(bool show);

    inline void set_show_stem_slash(bool show) { show_stem_slash_ = show; }

    bool slash();
    void set_slash(bool flag, bool stemless);
    void remove_markings_impl(bool keep_tremolo = false);

    inline DomHandleRange<Chord> grace_notes() const noexcept { return DomHandleRange<Chord>(score(), grace_notes_.as_span()); }

    inline const loia::Vec<ChordId> &grace_note_ids() const noexcept { return grace_notes_; }

    loia::Vec<Chord *> all_grace_chords_of_main_chord();

    void remove_all_grace_notes();

    GraceNotesView grace_notes_before(bool filter_unplayable = false) const;
    GraceNotesView grace_notes_after(bool filter_unplayable = false) const;

    inline loia::usize grace_index() const { return grace_index_; }

    inline void set_grace_index(loia::usize val) { grace_index_ = val; }

    Chord *grace_note_at(loia::usize idx) const;

    inline int line(bool up) const { return up ? up_line() : down_line(); }

    inline int line() const { return ldata()->up ? up_line() : down_line(); }

    int up_line() const;
    int down_line() const;
    double right_edge_impl() const;

    bool under_beam() const;

    inline const HookData *hook() const { return has_layout_data() && ldata()->hook ? &*ldata()->hook : nullptr; }

    inline HookData *mut_hook() { return has_layout_data() && ldata()->hook ? &*mutldata()->hook : nullptr; }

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

    inline void set_no_stem(bool val) { no_stem_ = val; }

    inline double space_lw() { return ldata()->space_lw; }

    inline double space_rw() { return ldata()->space_rw; }

    inline AutoOnOff combine_voice() const { return combine_voice_; }

    inline void set_combine_voice(AutoOnOff v) { combine_voice_ = v; }

    bool should_combine_voice() const;
    static bool combine_voice(const Chord *chord1, const Chord *chord2);

    inline PlayEventType play_event_type() const { return play_event_type_; }

    inline void set_play_event_type(PlayEventType v) { play_event_type_ = v; }

    loia::Vec<NoteEventList> get_note_event_lists();
    void set_note_event_lists(loia::Vec<NoteEventList> &nel);

    TremoloChordType tremolo_chord_type() const;

    inline DomHandleRange<Articulation> articulations() const noexcept {
        return DomHandleRange<Articulation>(score(), articulations_.as_span());
    }

    inline const loia::Vec<ArticulationId> &articulation_ids() const noexcept { return articulations_; }

    loia::FlatSet<SymId> articulation_symbol_ids() const;
    Articulation *has_articulation(const Articulation *);
    Tapping *tapping() const;

    inline bool has_single_articulation() const { return articulations_.size() == 1; }

    void update_articulations(const loia::FlatSet<SymId> &new_articulation_ids,
                              ArticulationsUpdateMode replace_mode = ArticulationsUpdateMode::INSERT);

    void local_spatium_changed_impl(double old_value, double new_value);
    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;
    bool is_user_modified_impl() const;

    void reset_impl();

    void sort_notes();

    Chord *next_tied_chord(bool backwards = false, bool same_size = true) const;

    Fraction end_tick_including_tied() const;

    Note *first_grace_or_note();

    void change_property_impl(Pid id, const PropertyValue &new_value, PropertyFlags ps);

    void style_changed_impl();

    inline bool allow_kerning_above() const { return ldata()->allow_kerning_above; }

    inline bool allow_kerning_below() const { return ldata()->allow_kerning_below; }

    void compute_kerning_exceptions();

    Ornament *find_ornament(bool for_playback = false) const;

    loia::SmallVec<Spanner *, 4> starting_spanners() const;
    loia::SmallVec<Spanner *, 4> ending_spanners() const;

    inline const loia::FlatSet<SpannerId> &starting_spanner_ids() const noexcept { return starting_spanners_; }

    inline const loia::FlatSet<SpannerId> &ending_spanner_ids() const noexcept { return ending_spanners_; }

    void add_starting_spanner(Spanner *spanner);
    void remove_starting_spanner(Spanner *spanner);
    void add_ending_spanner(Spanner *spanner);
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

    bool all_notes_tied_to_next() const;
    bool all_elements_invisible() const;

    using ParenthesisData = ::mu::engraving::ParenthesisData;

    struct ParenthesisGroup {
        NoteParenthesisInfo info;
        ParenthesisData left;
        ParenthesisData right;
    };

    const loia::Vec<ParenthesisGroup> &layout_parentheses() const;
    const ParenthesisGroup *layout_parenthesis_group(const Note *note) const;

    struct LayoutData : ChordRest::LayoutData {
        double space_lw = 0.0;
        double space_rw = 0.0;
        double default_stem_length = 0.0;
        bool allow_kerning_above = true;
        bool allow_kerning_below = true;
        StartEndSlurs start_end_slurs;
        double dot_pos_x = 0.0;
        // The up note's y where the Jianpu voice bands last put it: the system's slur
        // segments were laid out against it (ChordLayout::layout_voice_offsets).
        loia::Optional<double> jianpu_band_top;
        loia::Vec<ParenthesisGroup> parentheses;
        loia::Optional<StemData> stem;
        loia::Optional<HookData> hook;
        loia::Optional<StemSlashData> stem_slash;
        loia::Vec<LedgerLineData> ledger_lines;
    };
    DECLARE_LAYOUTDATA_METHODS(Chord)

private:

    friend struct CheckpointAccess;
    friend struct Factory;
    friend struct CloneDispatch;
    friend struct TremoloTwoChord;

    Chord(DummyParentOr<Segment> parent);
    Chord(const Chord &, bool link = false);

    void detach_tremolo_two_chord(TremoloTwoChord *cur);

    void process_siblings(loia::FnRef<void(EngravingItem *)> func) const;

    loia::Vec<NoteId> notes_; // sorted to decreasing line step
    NoteParenthesisInfoList note_parens_;

    struct StemOverride {
        Spatium user_length = 0.0_sp;
    };

    StemOverride stem_override_;
    bool show_stem_slash_ = false;

    ArpeggioId arpeggio_{};      // arpeggio which starts on the chord
    ArpeggioId span_arpeggio_{}; // arpeggio which spans over this chord

    TremoloTwoChordId tremolo_two_chord_{};
    TremoloSingleChordId tremolo_single_chord_{};

    loia::Vec<ChordId> grace_notes_; // storage for all grace notes
    loia::usize grace_index_ = 0;    // if this is a grace note, index in parent list

    bool is_trill_cue_note_ = false;

    DirectionV stem_direction_ = DirectionV::AUTO;
    NoteType note_type_ = NoteType::NORMAL; // mark grace notes: acciaccatura and appoggiatura
    bool no_stem_ = false;
    PlayEventType play_event_type_ = PlayEventType::AUTO; // play events were modified by user

    loia::FlatSet<SpannerId> starting_spanners_; // spanners starting on this item
    loia::FlatSet<SpannerId> ending_spanners_;   // spanners ending on this item

    AutoOnOff combine_voice_ = AutoOnOff::AUTO;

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
} // namespace mu::engraving

// --- src/engraving/dom/systemtext.h ---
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
//   SystemText
//---------------------------------------------------------

struct SystemText : StaffTextBase {
private:
    DECLARE_CLASSOF(ElementType::SYSTEM_TEXT)

public:
    SystemText(DummyParentOr<Segment> parent, TextStyleType = TextStyleType::SYSTEM, ElementType type = ElementType::SYSTEM_TEXT);
    SystemText(const SystemText &st);

    inline Segment *segment() const { return (Segment *) ownership_parent(); }

    PropertyValue property_default_with_style(Pid id, Sid sid) const;

protected:
    friend struct PropertyDispatch;
    SystemText(ElementType type, const SystemText &st);
    PropertyValue property_default_impl(Pid id) const;
};

inline SystemText *to_system_text(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_system_text());
    return static_cast<SystemText *>(e);
}

inline const SystemText *to_system_text(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_system_text());
    return static_cast<const SystemText *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/slurtie.h ---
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
struct System;

struct SlurTiePos {
    PointF p1;                 // start point of slur in system coordinates
    System *system1 = nullptr; // start system of slur
    PointF p2;                 // end point of slur in system coordinates
    System *system2 = nullptr; // end system of slur
};

struct SlurOffsets {
    PointF o[4];
};

struct UP {
    PointF p;   // layout position relative to pos()
    PointF off; // user offset in point units

    inline PointF pos() const noexcept { return p + off; }

    inline bool operator!=(const UP &up) const noexcept { return p != up.p || off != up.off; }
};

//    Helper class to optimize cubic Bezier curve points
//    calculation.

struct CubicBezier {
private:
    PointF p1;
    PointF p2;
    PointF p3;
    PointF p4;

public:
    inline CubicBezier(PointF input_p1, PointF input_p2, PointF input_p3, PointF input_p4)
        : p1(input_p1), p2(input_p2), p3(input_p3), p4(input_p4) {}

    inline PointF point_at_percent(double t) const {
        LOIA_DEBUG_ASSERT(t >= 0.0 && t <= 1.0);
        const double r = 1.0 - t;
        const PointF b123 = r * (r * p1 + t * p2) + t * (r * p2 + t * p3);
        const PointF b234 = r * (r * p2 + t * p3) + t * (r * p3 + t * p4);
        return r * b123 + t * b234;
    }
};

struct HopoTextData {
    Chord *start_chord = nullptr;
    Chord *end_chord = nullptr;
    ValueTextData text;
    bool is_hammer_on = true;
    bool is_valid = true;
};

struct SlurTieSegmentData {
    SpannerSegmentType spanner_segment_type = SpannerSegmentType::SINGLE;
    System *system = nullptr;
    loia::u32 authored_ordinal = 0;

    loia::Array<UP, static_cast<loia::usize>(Grip::GRIPS)> ups_arr{};
    loia::Array<PointF, static_cast<loia::usize>(Grip::GRIPS)> adjustment_offsets{};
    PointF end_point_off1;
    PointF end_point_off2;
    double extra_height = 0.0;

    muse::draw::PainterPath path;
    double mid_thickness = 0.0;
    Shape shape;
    loia::Vec<RectF> mask;
    PointF pos;
    PointF offset;
    Color color;
    int z = -1;
    track_idx_t track = muse::nidx;
    int staff_move = 0;
    double mag = 1.0;
    bool visible = true;
    bool autoplace = true;
    bool skip_draw = false;

    bool all_jump_points_inactive = false;
    SymId symbol = SymId::NO_SYM;
    PointF pos_relative_to_note;

    loia::Vec<HopoTextData> hopo_texts;

    inline const UP &ups(Grip i) const noexcept { return ups_arr[static_cast<loia::usize>(i)]; }

    inline UP &ups(Grip i) noexcept { return ups_arr[static_cast<loia::usize>(i)]; }

    inline void set_slur_offset(Grip i, const PointF &val) noexcept { ups_arr[static_cast<loia::usize>(i)].off = val; }

    inline PointF effective_pos() const noexcept { return pos + offset; }

    inline RectF bbox() const noexcept { return shape.bbox(); }

    inline double width() const noexcept { return bbox().width(); }

    inline staff_idx_t staff_idx() const noexcept { return track2staff(track); }

    inline staff_idx_t v_staff_idx() const noexcept { return track == muse::nidx ? muse::nidx : staff_idx() + staff_move; }

    inline bool is_single_type() const noexcept { return spanner_segment_type == SpannerSegmentType::SINGLE; }

    inline bool is_begin_type() const noexcept { return spanner_segment_type == SpannerSegmentType::BEGIN; }

    inline bool is_single_begin_type() const noexcept { return is_single_type() || is_begin_type(); }

    inline bool is_single_end_type() const noexcept { return is_single_type() || is_end_type(); }

    inline bool is_middle_type() const noexcept { return spanner_segment_type == SpannerSegmentType::MIDDLE; }

    inline bool is_end_type() const noexcept { return spanner_segment_type == SpannerSegmentType::END; }

    inline bool add_to_skyline() const noexcept { return visible && autoplace && !skip_draw; }

    bool autoplace_enabled(const EngravingItem &owner) const;

    inline bool is_edited() const noexcept {
        for (const UP &u : ups_arr) {
            if (!u.off.is_null()) {
                return true;
            }
        }
        return false;
    }

    inline bool is_end_points_edited() const noexcept { return !(ups(Grip::START).off.is_null() && ups(Grip::END).off.is_null()); }

    inline void add_adjustment_offset(const PointF &off, Grip grip) noexcept { adjustment_offsets[static_cast<loia::usize>(grip)] += off; }

    inline void reset_adjustment_offset() noexcept { adjustment_offsets.fill(PointF()); }

    inline PointF adjustment_offset(Grip grip) const noexcept { return adjustment_offsets[static_cast<loia::usize>(grip)]; }

    PointF page_pos() const;
};

//   @P lineType       int  (0 - solid, 1 - dotted, 2 - dashed, 3 - wide dashed)
//   @P slurDirection  enum (Direction.AUTO, Direction.DOWN, Direction.UP)
//   @P maskSlurTie    enum (AutoOnOff.AUTO, AutoOnOff.ON, AutoOnOff.OFF)

struct SlurTie : Spanner {

public:
    SlurTie(const ElementType &type, EngravingObject *parent);
    SlurTie(const SlurTie &);

protected:
    SlurTie(ElementType type, const SlurTie &);

public:
    ~SlurTie();

    struct LayoutData : Spanner::LayoutData {
        loia::Optional<bool> up;
        loia::Vec<SlurTieSegmentData> slur_segments;

        ~LayoutData() noexcept;
    };
    DECLARE_LAYOUTDATA_METHODS(SlurTie)

    inline bool up() const {
        const auto *ld = ldata();
        return is_layout_data_current() ? ld->up.value_or(slur_direction_ != DirectionV::DOWN) : slur_direction_ != DirectionV::DOWN;
    }

    inline void set_up(bool val) { mutldata()->up = val; }

    const loia::Vec<SlurTieSegmentData> &slur_segments() const;

    SlurTieSegmentData *front_slur_segment();
    const SlurTieSegmentData *front_slur_segment() const;
    SlurTieSegmentData *back_slur_segment();
    const SlurTieSegmentData *back_slur_segment() const;
    SlurTieSegmentData *slur_segment_at(loia::usize n);
    const SlurTieSegmentData *slur_segment_at(loia::usize n) const;

    void move_segment_to_system(loia::u32 seg_idx, System *s);
    loia::u32 get_next_layout_system_segment(System *system);
    void erase_slur_segments();
    void erase_detached_slur_segments();

    void reset_impl();

    inline DirectionV slur_direction() const { return slur_direction_; }

    inline void set_slur_direction(DirectionV d) { slur_direction_ = d; }

    inline SlurStyleType style_type() const { return style_type_; }

    inline void set_style_type(SlurStyleType type) { style_type_ = type; }

    inline AutoOnOff mask_slur_tie() const { return mask_slur_tie_; }

    inline void set_mask_slur_tie(AutoOnOff val) { mask_slur_tie_ = val; }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid id) const;

    void fixup_segments(unsigned nsegs);

    double scaling_factor() const;
    double end_width() const;
    double mid_width() const;
    double dotted_width() const;

protected:

    DirectionV slur_direction_ = DirectionV::AUTO;

private:

    SlurStyleType style_type_ = SlurStyleType::UNDEFINED;
    AutoOnOff mask_slur_tie_ = AutoOnOff::AUTO;
};

inline SlurTie *to_slur_tie(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_slur_tie());
    return static_cast<SlurTie *>(e);
}

inline const SlurTie *to_slur_tie(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_slur_tie());
    return static_cast<const SlurTie *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/textlinebase.h ---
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
struct EngravingItem;
struct TextLineBase;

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
    M_PROPERTY(loia::String, begin_text, set_begin_text)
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
    M_PROPERTY(loia::String, continue_text, set_continue_text)
    M_PROPERTY(Align, continue_text_align, set_continue_text_align)
    M_PROPERTY(AlignH, continue_text_position, set_continue_text_position)
    M_PROPERTY(loia::String, continue_font_family, set_continue_font_family)
    M_PROPERTY(double, continue_font_size, set_continue_font_size)
    M_PROPERTY(FontStyle, continue_font_style, set_continue_font_style)
    M_PROPERTY(PointF, continue_text_offset, set_continue_text_offset)

    M_PROPERTY2(TextPlace, end_text_place, set_end_text_place, TextPlace::AUTO)
    M_PROPERTY2(double, end_text_musical_symbols_scale, set_end_text_musical_symbols_scale, 1.0)
    M_PROPERTY2(double, end_text_music_symbols_size, set_end_text_music_symbols_size, 12.0)
    M_PROPERTY(loia::String, end_text, set_end_text)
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
} // namespace mu::engraving

// --- src/engraving/dom/part.h ---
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
struct Staff;
struct Score;
struct SharedPart;
struct InstrumentTemplate;

struct TrackRange {
    track_idx_t start_track = muse::nidx;
    track_idx_t end_track = muse::nidx;
};

//---------------------------------------------------------
//   @@ Part
//   @P endTrack        int         (read only)
//   @P harmonyCount    int         (read only)
//   @P hasDrumStaff    bool        (read only)
//   @P hasPitchedStaff bool        (read only)
//   @P hasTabStaff     bool        (read only)
//   @P instrumentId    string      (read only)
//   @P longName        string
//   @P lyricCount      int         (read only)
//   @P midiChannel     int         (read only)
//   @P midiProgram     int         (read only)
//   @P mute            bool
//   @P partName        string      name of the part, used in the mixer
//   @P shortName       string
//   @P show            bool        check/set whether or not a part is shown
//   @P startTrack      int         (read only)
//   @P volume          int
//---------------------------------------------------------

struct Part : EngravingObject {
private:
    DECLARE_CLASSOF(ElementType::PART)

public:
    static const Fraction main_instrument_tick;

    Part(Score *score = nullptr, ElementType type = ElementType::PART);
    Part(CheckpointCopyTag, const Part &other);
    Part(const Part &) = delete;
    Part &operator=(const Part &) = delete;
    ~Part();

    inline void clear_dom_links_for_rollback() noexcept {
        staves_.clear();
        instruments_.clear();
        harp_diagrams_.clear();
        string_tunings_.clear();
        shared_part_ = {};
        EngravingObject::clear_dom_links_for_rollback();
    }

    inline Instrument *primary_instrument() noexcept { return primary_instrument_ ? primary_instrument_->get() : nullptr; }

    inline const Instrument *primary_instrument() const noexcept { return primary_instrument_ ? primary_instrument_->get() : nullptr; }

    inline InstrumentList &mut_instruments_for_rollback() noexcept { return instruments_; }

    void init_from_instr_template(const InstrumentTemplate *);

    const muse::ID &id() const;
    void set_id(const muse::ID &id);

    loia::usize nstaves() const;
    loia::usize visible_staves_count() const;
    loia::usize layout_visible_staves_count() const;
    DomHandleRange<Staff> staves() const noexcept;

    inline const loia::Vec<StaffId> &staff_ids() const noexcept { return staves_; }

    loia::FlatSet<staff_idx_t> stave_idx_list() const;
    void append_staff(Staff *staff);
    void detach_staff(Staff *staff);
    void clear_staves();

    Staff *staff(staff_idx_t idx) const;
    loia::String family_id() const;

    TrackRange track_range() const;

    InstrumentTrackIdList instrument_track_id_list() const;
    InstrumentTrackIdSet instrument_track_id_set() const;

    loia::String long_name(const Fraction &tick = {-1, 1}) const;
    loia::String short_name(const Fraction &tick = {-1, 1}) const;
    loia::String instrument_name(const Fraction &tick = {-1, 1}) const;
    loia::String instrument_id(const Fraction &tick = {-1, 1}) const;

    void set_long_name(const loia::String &s, const Fraction &tick = {-1, 1});
    void set_short_name(const loia::String &s, const Fraction &tick = {-1, 1});
    void set_long_name_all(const loia::String &s);  // For all instruments in _instruments
    void set_short_name_all(const loia::String &s); // For all instruments in _instruments

    int number(const Fraction &tick = {-1, 1}) const;
    void set_number(int v, const Fraction &tick = {-1, 1});

    loia::String transposition(const Fraction &tick = {-1, 1}) const;
    void set_transposition(const loia::String &s, const Fraction &tick = {-1, 1});

    void set_plain_long_name(const loia::String &s);
    void set_plain_short_name(const loia::String &s);
    void set_plain_long_name_all(const loia::String &s);
    void set_plain_short_name_all(const loia::String &s);

    void set_staves(int);

    int midi_program() const;
    void set_midi_program(int, int bank = 0);

    int midi_channel() const;
    int midi_port() const;
    void set_midi_channel(int ch, int port = -1, const Fraction &tick = {-1, 1}); // tick != -1 for InstrumentChange

    void insert_staff(Staff *, staff_idx_t idx);
    void remove_staff(Staff *);
    bool show() const;
    bool layout_show() const;

    inline void set_show(bool val) { show_ = val; }

    inline bool soloist() const { return soloist_; }

    inline void set_soloist(bool val) { soloist_ = val; }

    Instrument *instrument(Fraction = {-1, 1});
    const Instrument *instrument(Fraction = {-1, 1}) const;
    const Instrument *instrument_by_id(const loia::String &id) const;
    void set_instrument(loia::Box<Instrument>);
    void set_instrument(const Instrument &);
    void set_instrument_at(Instrument &, const Fraction &);
    void remove_instrument(Instrument *, const Fraction &);
    const InstrumentList &instruments() const;

    loia::BTreeMap<int, StringTunings *> string_tunings() const;

    inline const loia::BTreeMap<int, StringTuningsId> &string_tuning_ids() const noexcept { return string_tunings_; }

    const StringData *string_data(const Fraction &tick, staff_idx_t staff_idx) const;
    void add_string_tunings(StringTunings *string_tunings);
    void remove_string_tunings(StringTunings *string_tunings);
    StringTunings *next_string_tuning(const Fraction &tick) const;

    void insert_time(const Fraction &tick, const Fraction &len);

    loia::BTreeMap<int, HarpPedalDiagram *> harp_diagrams() const;

    inline const loia::BTreeMap<int, HarpPedalDiagramId> &harp_diagram_ids() const noexcept { return harp_diagrams_; }

    void add_harp_diagram(HarpPedalDiagram *);
    void remove_harp_diagram(HarpPedalDiagram *);
    void clear_harp_diagrams();
    HarpPedalDiagram *current_harp_diagram(const Fraction &) const;
    HarpPedalDiagram *next_harp_diagram(const Fraction &) const;
    HarpPedalDiagram *prev_harp_diagram(const Fraction &) const;
    Fraction current_harp_diagram_tick(const Fraction &) const;

    loia::String part_name() const;

    bool is_visible() const;

    PropertyValue get_property_impl(Pid) const;
    bool set_property_impl(Pid, const PropertyValue &);

    int lyric_count() const;
    int harmony_count() const;
    bool has_pitched_staff() const;
    bool has_tab_staff() const;
    bool has_drum_staff() const;

    void update_harmony_channels(bool is_do_on_instrument_changed, bool check_removal = false);
    const InstrChannel *harmony_channel() const;
    bool has_chord_symbol() const;

    const Part *master_part() const;
    Part *master_part();

    inline AutoOnOff hide_when_empty() const { return hide_when_empty_; }

    inline void set_hide_when_empty(AutoOnOff v) { hide_when_empty_ = v; }

    inline bool hide_staves_when_individually_empty() const { return hide_staves_when_individually_empty_; }

    inline void set_hide_staves_when_individually_empty(bool v) { hide_staves_when_individually_empty_ = v; }

    inline PreferSharpFlat prefer_sharp_flat() const { return prefer_sharp_flat_; }

    inline void set_prefer_sharp_flat(PreferSharpFlat v) { prefer_sharp_flat_ = v; }

    const Part *origin_part(track_idx_t track, const Fraction &tick) const;
    Part *origin_part(track_idx_t track, const Fraction &tick);

    inline SharedPart *shared_part() const noexcept { return resolve_dom_handle(score_, shared_part_); }

    inline SharedPartId shared_part_id() const noexcept { return shared_part_; }

    void set_shared_part(SharedPart *p);

private:
    friend struct CheckpointAccess;
    friend struct SharedPart;

    static loia::String plain_part_name(const Instrument *instrument);

    loia::Optional<loia::Box<Instrument>> primary_instrument_;
    // Timed entries borrow from score annotations and follow their add/remove operations.
    InstrumentList instruments_;
    loia::Vec<StaffId> staves_;
    muse::ID id_ = ::mu::engraving::invalid_id; ///< used for MusicXML import
    bool show_ = false;                         ///< show part in partitur if true
    bool soloist_ = false;                      ///< used in score ordering

    /// Hide staves in this part when empty
    AutoOnOff hide_when_empty_ = AutoOnOff::AUTO;

    /// Hide staves when they are individually empty, rather than only if all this part's staves are empty
    bool hide_staves_when_individually_empty_ = false;

    PreferSharpFlat prefer_sharp_flat_ = PreferSharpFlat::AUTO;

    loia::BTreeMap<int, HarpPedalDiagramId> harp_diagrams_;
    loia::BTreeMap<int, StringTuningsId> string_tunings_;

    SharedPartId shared_part_{};
};

inline Part *to_part(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_part());
    return static_cast<Part *>(e);
}

inline const Part *to_part(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_part());
    return static_cast<const Part *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/slur.h ---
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
struct Slur : SlurTie {
private:
    DECLARE_CLASSOF(ElementType::SLUR)

public:
    Slur(DummyParentOr<EngravingItem> parent, ElementType type = ElementType::SLUR);
    Slur(const Slur &);

    struct StemFloated {
        bool left = false;
        bool right = false;

        inline void reset() {
            left = false;
            right = false;
        }
    };

    /// temporary HACK for correct guitar pro import
    enum ConnectedElement : unsigned char { NONE, GLISSANDO };

    inline ~Slur() {}

    void set_track_impl(track_idx_t val);

    PropertyValue get_property_impl(Pid property_id) const;
    PropertyValue property_default_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &v);

    bool is_cross_staff();
    bool has_cross_beams();

    inline const StemFloated &stem_floated() const { return stem_floated_; }

    inline StemFloated &stem_floated() { return stem_floated_; }

    double scaling_factor_impl() const;

    void change_incoming(bool incoming);
    void change_outgoing(bool outgoing);
    void set_incoming(bool incoming);
    void set_outgoing(bool outgoing);
    bool is_incoming() const;
    bool is_outgoing() const;

    void change_start_end_elements(ChordRest *scr, ChordRest *ecr);

protected:
    Slur(ElementType type, const Slur &);

private:
    M_PROPERTY2(ConnectedElement, connected_element, set_connected_element, ConnectedElement::NONE)
    M_PROPERTY2(PartialSpannerDirection, partial_spanner_direction, set_partial_spanner_direction, PartialSpannerDirection::NONE)

    PartialSpannerDirection calc_incoming_direction(bool incoming);
    PartialSpannerDirection calc_outgoing_direction(bool outgoing);

    friend struct Factory;

    StemFloated stem_floated_; // end point position is attached to stem but floated towards the note
};

inline Slur *to_slur(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_slur());
    return static_cast<Slur *>(e);
}

inline const Slur *to_slur(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_slur());
    return static_cast<const Slur *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/tie.h ---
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
struct TieJumpPointList;
struct TieJumpPoint;

struct Tie : SlurTie {
private:
    DECLARE_CLASSOF(ElementType::TIE)

public:
    Tie(EngravingObject *parent = 0);
    Tie(const Tie &t);

    ~Tie() = default;

    Note *start_note() const;
    Note *start_note_impl() const;
    void set_start_note(Note *note);
    void set_start_note_impl(Note *note);
    Note *end_note() const;

    void set_end_note(Note *note);

    inline void set_end_note_impl(Note *note) { set_end_element((EngravingItem *) note); }

    inline bool is_inside() const { return is_inside_; }

    inline void set_is_inside(bool val) { is_inside_ = val; }

    bool is_outer_tie_of_chord(Grip start_or_end) const;
    bool has_tied_second_inside() const;
    bool is_cross_staff() const;

    PropertyValue get_property_impl(Pid property_id) const;
    PropertyValue property_default_impl(Pid id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &v);

    double scaling_factor_impl() const;
    double min_shoulder_height() const;
    double max_shoulder_height() const;

    inline const TiePlacement &tie_placement() const { return tie_placement_; }

    inline void set_tie_placement(const TiePlacement &val) { tie_placement_ = val; }

    // Outgoing ties before repeats
    void update_possible_jump_points();
    void add_ties_to_jump_points();
    void remove_ties_from_jump_points();
    bool all_jump_points_inactive() const;
    bool all_jump_points_inactive_impl() const;
    TieJumpPointList *tie_jump_points();
    TieJumpPointList *tie_jump_points_impl();
    const TieJumpPointList *tie_jump_points() const;
    const TieJumpPointList *tie_jump_points_impl() const;

    // Incoming ties after repeats
    inline void set_jump_point(TieJumpPoint *jump_point) { jump_point_ = jump_point; }

    void update_start_tie_on_removal();

    inline TieJumpPoint *jump_point() const { return jump_point_; }

    Tie *start_tie() const;

    static void change_tie_type(Tie *old_tie, Note *end_note = nullptr);

protected:
    Tie(const ElementType &type, EngravingObject *parent = nullptr);
    Tie(ElementType type, const Tie &t);

    bool is_inside_ = false;
    TiePlacement tie_placement_ = TiePlacement::AUTO;

    // Jump point information for incoming ties after repeats
    TieJumpPoint *jump_point_ = nullptr;
    TieJumpPointList *start_tie_jump_points() const;
};

inline Tie *to_tie(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_tie());
    return static_cast<Tie *>(e);
}

inline const Tie *to_tie(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_tie());
    return static_cast<const Tie *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/chordtextlinebase.h ---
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
//   @@ ChordTextLineBase
//---------------------------------------------------------

struct ChordTextLineBase : TextLineBase {
public:
    ChordTextLineBase(const ElementType &type, EngravingObject *parent, ElementFlags = ElementFlag::NOTHING);

    void do_compute_end_element_impl();
};
} // namespace mu::engraving

// --- src/engraving/dom/note.h ---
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
struct AccidentalState;
struct Chord;
struct Factory;
struct LaissezVib;
struct PartialTie;
struct Score;
struct Spanner;
struct StaffType;
struct Text;
struct Tie;
enum class AccidentalType : unsigned char;
enum class NoteType : unsigned char;
struct NoteParenthesisInfo;

inline constexpr int max_dots = 4;

// LINE ATTACHMENT POINT
// Represents the attachment point of any line (tie, slur, glissando...)
// with respect to the note. Each note can hold a vector of line attach points, which
// it may use to make spacing decision with the surrounding items.
struct LineAttachPoint {
    inline LineAttachPoint(EngravingItem *l, double x, double y, bool start) : line_(l), pos_(PointF(x, y)), start_(start) {}

    inline const EngravingItem *line() const { return line_; }

    inline const PointF pos() const { return pos_; }

    inline bool start() const { return start_; }

private:
    EngravingItem *line_ = nullptr;
    PointF pos_ = PointF(0.0, 0.0);
    bool start_ = true;
};

struct NoteHead final : Symbol {
private:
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
private:
    DECLARE_CLASSOF(ElementType::NOTE)

public:
    AuthoredOverrideTable authored_overrides;

    enum class SlideType : unsigned char { UNDEFINED = 0, UP_TO_NOTE, DOWN_TO_NOTE, UP_FROM_NOTE, DOWN_FROM_NOTE };

    enum DisplayFretOption : signed char { HIDE = -1, NO_HARMONIC, NATURAL_HARMONIC, ARTIFICIAL_HARMONIC };

    ~Note();

    inline void clear_dom_links_for_rollback() noexcept {
        accidental_ = {};
        el_.clear();
        tie_for_ = {};
        tie_back_ = {};
        spanner_for_.clear();
        spanner_back_.clear();
        EngravingItem::clear_dom_links_for_rollback();
    }

    inline void rebind_jump_points_after_restore() noexcept { jump_points_.rebind_owner(this); }

    loia::Vec<Note *> compound_notes() const;

    Note &operator=(const Note &) = delete;

    inline Chord *chord() const noexcept {
        const ObjectId p = parent_id();
        return p.type() == ElementType::CHORD ? resolve_dom_handle(score_, DomHandle<Chord>{p.id}) : nullptr;
    }

    void set_ownership_parent(DummyParentOr<Chord> ch);

    void unlink_tracked_impl();

    double mag_impl() const;
    EngravingItem *element_base_impl() const;

    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);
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

    inline NoteHeadGroup head_group() const { return head_group_; }

    inline NoteHeadType head_type() const { return head_type_; }

    void set_head_scheme(NoteHeadScheme val);
    void set_head_group(NoteHeadGroup val);
    void set_head_type(NoteHeadType t);

    void set_pitch(int val, bool notify_about_changed = true);
    void set_pitch(int pitch, int tpc1, int tpc2);

    inline int pitch() const { return pitch_; }

    inline double cent_offset() const { return cent_offset_; }

    inline void set_cent_offset(double v) { cent_offset_ = v; }

    inline int quarter_tone_offset() const { return static_cast<int>(loia::round(cent_offset_ / 50)); }

    int ottave_capo_fret() const;
    int linked_ottava_pitch_offset() const;
    int ppitch() const; // playback pitch
    int epitch() const; // effective pitch
    int octave() const;
    int playing_octave() const;

    inline double tuning() const { return tuning_; }

    inline void set_tuning(double v) { tuning_ = v; }

    double playing_tuning() const;

    int transposition() const;

    inline bool fixed() const { return fixed_; }

    inline void set_fixed(bool v) { fixed_ = v; }

    inline int fixed_line() const { return fixed_line_; }

    inline void set_fixed_line(int v) { fixed_line_ = v; }

    int tpc() const;

    inline int tpc1() const { return tpc_[0]; } // non transposed tpc

    inline int tpc2() const { return tpc_[1]; } // transposed tpc

    void set_tpc(int v);

    inline void set_tpc1(int v) { tpc_[0] = v; }

    inline void set_tpc2(int v) { tpc_[1] = v; }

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

    inline void set_line(int n) { line_ = n; }

    inline int fret() const { return fret_; }

    inline void set_fret(int val) { fret_ = val; }

    inline float harmonic_fret() const { return harmonic_fret_; }

    inline void set_harmonic_fret(float val) { harmonic_fret_ = val; }

    inline int harmonic_pitch_offset() const { return harmonic_pitch_offset_; }

    inline void set_harmonic_pitch_offset(int val) { harmonic_pitch_offset_ = val; }

    inline DisplayFretOption display_fret() const { return display_fret_; }

    inline void set_display_fret(DisplayFretOption val) { display_fret_ = val; }

    inline loia::String fret_string() const { return ldata()->fret_string; }

    bool negative_fret_used() const;

    inline int string() const { return string_; }

    inline void set_string(int val) { string_ = val; }

    int string_or_line() const;

    inline bool ghost() const { return ghost_; }

    inline bool display_ghost() const {
        const auto *ld = ldata();
        return is_layout_data_current() ? ld->ghost.value_or(ghost_) : ghost_;
    }

    inline bool display_visible() const {
        const auto *ld = ldata();
        return is_layout_data_current() ? ld->visible.value_or(visible()) : visible();
    }

    bool collect_for_drawing_impl() const;

    inline void set_ghost(bool val) { ghost_ = val; }

    inline bool dead_note() const { return dead_note_; }

    inline void set_dead_note(bool dead_note) { dead_note_ = dead_note; }

    inline bool fret_conflict() const { return fret_conflict_; }

    inline void set_fret_conflict(bool val) { fret_conflict_ = val; }

    void add_impl(EngravingItem *);
    void remove_impl(EngravingItem *);

    inline bool is_small() const { return is_small_; }

    void set_small(bool val);

    inline bool play() const { return play_; }

    inline void set_play(bool val) { play_ = val; }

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
    Note *first_tied_note(bool ignore_playback = true) const;
    Note *last_tied_note(bool ignore_playback = true) const;

    int unison_index() const;
    void disconnect_tied_notes();
    void connect_tied_notes();

    void setup_after_read(const Fraction &tick, bool paste_mode);

    inline bool hidden() const { return hidden_; }

    inline void set_hidden(bool val) { hidden_ = val; }

    inline bool dots_hidden() const { return ldata()->dots_hidden; }

    NoteType note_type() const;

    inline DomHandleRange<EngravingItem> el() const noexcept { return DomHandleRange<EngravingItem>(score(), el_.as_span()); }

    inline const loia::Vec<ItemId> &el_ids() const noexcept { return el_; }

    inline int subchannel() const { return subchannel_; }

    inline void set_subchannel(int val) { subchannel_ = val; }

    inline DirectionH user_mirror() const { return user_mirror_; }

    inline void set_user_mirror(DirectionH d) { user_mirror_ = d; }

    inline DirectionV user_dot_position() const { return user_dot_position_; }

    inline void set_user_dot_position(DirectionV d) { user_dot_position_ = d; }

    inline DirectionV dot_position() const { return ldata()->dot_position; }

    bool dot_is_up() const; // actual dot position

    void reset_impl();

    float user_velocity_fraction() const;

    inline int user_velocity() const { return user_velocity_; }

    inline void set_user_velocity(int v) { user_velocity_ = v; }

    void set_on_time_offset(int v);
    void set_off_time_offset(int v);

    int customize_velocity(int velo) const;

    inline const NoteDotData *dot(int n) const { return n >= 0 && loia::usize(n) < dots().size() ? &dots()[n] : nullptr; }

    const loia::Vec<NoteDotData> &dots() const;

    struct JianpuOctaveDotData {
        PointF pos;
        RectF bbox;
        double radius = 0.0;
        double len = 0.0;
        track_idx_t track = muse::nidx;
        bool above = false;
        bool visible = true;
    };

    const loia::Vec<JianpuOctaveDotData> &jianpu_octave_dots() const;

    inline loia::String jianpu_digit() const { return has_layout_data() ? ldata()->jianpu_digit : loia::String(); }

    inline loia::String jianpu_accidental() const { return has_layout_data() ? ldata()->jianpu_accidental : loia::String(); }

    void update_accidental(AccidentalState *);
    void update_line();
    void set_nval(const NoteVal &, Fraction = {-1, 1});

    inline NoteEventList &play_events() { return play_events_; }

    inline const NoteEventList &play_events() const { return play_events_; }

    inline NoteEvent *note_event(int idx) { return &play_events_[idx]; }

    inline void set_play_events(const NoteEventList &l) { play_events_ = l; }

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

    loia::Vec<Note *> tied_notes() const;

    inline void set_off_time_type(int v) { off_time_type_ = v; }

    inline void set_on_time_type(int v) { on_time_type_ = v; }

    inline int off_time_type() const { return off_time_type_; }

    inline int on_time_type() const { return on_time_type_; }

    void attach_slide(SlideType slide_type);

    bool has_slide_to_note() const;
    bool has_slide_from_note() const;

    inline SlideType slide_to_type() const { return slide_to_type_; }

    inline SlideType slide_from_type() const { return slide_from_type_; }

    void set_parentheses_mode_impl(const ParenthesesMode &v, bool add_to_linked = true, bool generated = false);

    const NoteParenthesisInfo *parenthesis_info() const;

    inline void set_harmonic(bool val) { harmonic_ = val; }

    inline bool harmonic() const { return harmonic_; }

    bool is_grace() const;

    bool is_pre_bend_or_dive_start() const;
    bool is_grace_bend_start() const;
    bool is_continuation_of_bend() const;

    bool has_another_straight_above_or_below(bool above) const;

    inline loia::Vec<LineAttachPoint> &line_attach_points() { return mutldata()->line_attach_points; }

    inline const loia::Vec<LineAttachPoint> &line_attach_points() const { return ldata()->line_attach_points; }

    inline void add_start_line_attach_point(PointF point, EngravingItem *line) { add_line_attach_point(point, line, true); }

    inline void add_end_line_attach_point(PointF point, EngravingItem *line) { add_line_attach_point(point, line, false); }

    PointF pos_in_staff_coordinates();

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

    inline void set_override_bend_visibility_rules(bool v) { override_bend_visibility_rules_ = v; }

    inline bool hide_generated_parens() const { return hide_generated_parens_; }

    inline void set_hide_generated_parens(bool v) { hide_generated_parens_ = v; }

    inline TieJumpPointList *tie_jump_points() { return &jump_points_; }

    inline const TieJumpPointList *tie_jump_points() const { return &jump_points_; }

    bool is_exact_unison(Note *other);

    struct LayoutData : public EngravingItem::LayoutData {
        bool dots_hidden = false;
        loia::String fret_string;
        loia::Vec<LineAttachPoint> line_attach_points;
        DirectionV dot_position = DirectionV::AUTO;
        loia::Vec<NoteDotData> dots;
        // Jianpu display derived from pitch and key during layout; the note itself stays unchanged.
        loia::String jianpu_digit;
        loia::String jianpu_accidental;
        // Measured with the fonts that draw them, in note coordinates. Drawing, beams,
        // dots and chord stacking anchor on the digit box; the ink box, which is the bbox,
        // adds the drawn digit and accidental, which a large font or an accidental can
        // take outside the digit box.
        static constexpr double jianpu_accidental_mag = 0.7;
        RectF jianpu_digit_box;
        PointF jianpu_digit_baseline;
        PointF jianpu_accidental_baseline;
        RectF jianpu_accidental_box;
        RectF jianpu_ink_box;
        loia::Vec<JianpuOctaveDotData> jianpu_octave_dots;
        loia::Optional<bool> visible;
        loia::Optional<bool> ghost;
        ld_field<bool> use_tablature = {"[Note] useTablature", false};
        ld_field<SymId> cached_notehead_sym = {"[Note] cachedNoteheadSym",
                                               SymId::NO_SYM};                      // use in draw to avoid recomputing at every update
        ld_field<SymId> cached_sym_null = {"[Note] cachedSymNull", SymId::NO_SYM};  // additional symbol for some transparent notehead
        ld_field<bool> mirror = {"[Note] mirror", false};                           // True if note is mirrored at stem.
        ld_field<bool> has_generated_parens = {"[Note] hasGeneratedParens", false}; // Should generated parens be created
    };
    DECLARE_LAYOUTDATA_METHODS(Note)

private:

    friend struct CheckpointAccess;
    friend struct CloneDispatch;
    friend struct Factory;
    Note(DummyParentOr<Chord> ch);
    Note(const Note &, bool link = false);

    void add_spanner(Spanner *);
    void remove_spanner(Spanner *);
    int concert_pitch_idx() const;
    void update_rel_line(int abs_line, bool undoable);

    static loia::Vec<Note *> find_tied_notes(Note *start_note, bool follow_partial_ties = true);

    void get_note_list_for_dots(loia::Vec<Note *> &top_down_notes, loia::Vec<Note *> &bottom_up_notes, loia::Vec<int> &anchored_dots);

    void add_line_attach_point(PointF point, EngravingItem *line, bool start);

    bool ghost_ = false;     // ghost note
    bool dead_note_ = false; // dead note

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

    bool hide_generated_parens_ = false;

    SlideType slide_to_type_ = SlideType::UNDEFINED;
    SlideType slide_from_type_ = SlideType::UNDEFINED;

    DirectionH user_mirror_ = DirectionH::AUTO;       ///< user override of mirror
    DirectionV user_dot_position_ = DirectionV::AUTO; ///< user override of dot position

    NoteHeadScheme head_scheme_ = NoteHeadScheme::HEAD_AUTO;
    NoteHeadGroup head_group_ = NoteHeadGroup::HEAD_NORMAL;
    NoteHeadType head_type_ = NoteHeadType::HEAD_AUTO;

    VeloType velo_type_ = VeloType::USER_VAL;

    int off_time_type_ = 0; // compatibility only 1 - user(absolute), 2 - offset (%)
    int on_time_type_ = 0;  // compatibility only 1 - user, 2 - offset

    int subchannel_ = 0;                       // articulation
    int line_ = ::mu::engraving::invalid_line; // y-Position; 0 - top line.
    int fret_ = -1;                            // for tablature view
    float harmonic_fret_ = -1.0;
    int harmonic_pitch_offset_ = 0;
    DisplayFretOption display_fret_ = DisplayFretOption::NO_HARMONIC;
    int string_ = -1;
    mutable int tpc_[2] = {Tpc::TPC_INVALID, Tpc::TPC_INVALID}; // tonal pitch class  (concert/transposing)
    mutable int pitch_ = 0;                                     // Note pitch as midi value (0 - 127).
    mutable double cent_offset_ = 0.0;                          // Pitch offset in cents (100 cents = 1 semitone)

    int user_velocity_ = 0; // velocity user offset in percent, or absolute velocity for this note
    int fixed_line_ = 0;    // fixed line number if _fixed == true
    double tuning_ = 0.0;   // pitch offset in cent, playable only by internal synthesizer

    AccidentalId accidental_{};

    TieId tie_for_{};
    TieId tie_back_{};

    bool harmonic_ = false;

    bool has_parens_ = false;

    loia::Vec<ItemId> el_; // fingering, other text, symbols or images
    NoteEventList play_events_;
    loia::Vec<SpannerId> spanner_for_;
    loia::Vec<SpannerId> spanner_back_;

    TieJumpPointList jump_points_{this};
};

inline Note *to_note(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_note());
    return static_cast<Note *>(e);
}

inline const Note *to_note(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_note());
    return static_cast<const Note *>(e);
}
} // namespace mu::engraving
