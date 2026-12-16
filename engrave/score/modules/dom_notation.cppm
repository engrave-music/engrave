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

#include "engrave/base/macros/global.h"
#include "engrave/score/macros.h"

export module engrave.score.dom:notation;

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
import :chord_note;
import :slurs;

export namespace engrave::score {

//---------------------------------------------------------
//   ArticulationInfo
//    gives infos about note attributes
//---------------------------------------------------------

enum struct ArticulationCategory : unsigned char {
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
using ArticulationCategories = ::engrave::base::Flags<ArticulationCategory>;
DECLARE_OPERATORS_FOR_FLAGS(ArticulationCategories)

enum struct ArticulationAnchor : char {
    TOP,    // attribute is always placed at top
    BOTTOM, // attribute is placed at bottom
    AUTO,   // anchor depends on chord direction, away from stem
};

enum struct ArticulationStemSideAlign : char {
    // horizontal align for stem-side articulation layout
    STEM,     // attribute is placed directly over the stem
    NOTEHEAD, // attribute is centered on the notehead
    AVERAGE,  // attribute is placed at the average of stem pos and notehead center
};

// flags:
enum struct ArticulationShowIn : char { PITCHED_STAFF = 1, TABLATURE = 2 };

constexpr ArticulationShowIn operator|(ArticulationShowIn a1, ArticulationShowIn a2) {
    return static_cast<ArticulationShowIn>(static_cast<unsigned char>(a1) | static_cast<unsigned char>(a2));
}

constexpr bool operator&(ArticulationShowIn a1, ArticulationShowIn a2) {
    return static_cast<unsigned char>(a1) & static_cast<unsigned char>(a2);
}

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
    friend struct TxTraits<Articulation>;
protected:
    Articulation(Articulation &&) noexcept = default;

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

    inline void set_direction(DirectionV d) {
        before_write();
        direction_ = d;
    }

    inline DirectionV direction() const { return direction_; }

    ChordRest *chord_rest() const;
    Segment *segment() const;
    Measure *measure() const;
    System *system() const;
    Page *page() const;

    inline ArticulationAnchor anchor() const { return anchor_; }

    inline void set_anchor(ArticulationAnchor v) {
        before_write();
        anchor_ = v;
    }

    inline OrnamentStyle ornament_style() const { return ornament_style_; }

    inline void set_ornament_style(OrnamentStyle val) {
        before_write();
        ornament_style_ = val;
    }

    inline bool play_articulation() const { return play_articulation_; }

    inline void set_play_articulation(bool val) {
        before_write();
        play_articulation_ = val;
    }

    inline loia::String channel_name() const { return channel_name_; }

    inline void set_channel_name(const loia::String &s) {
        before_write();
        channel_name_ = s;
    }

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

    Text *create_layout_text() const;

    void set_up(bool val);
    void set_up(bool val, rendering::score::LayoutDataStore &store) const;

    inline bool up() const {
        return is_layout_data_current() && ldata()->up.has_value() ? ldata()->up.value() : direction_ != DirectionV::DOWN;
    }

protected:
    friend struct engrave::score::Factory;
    Articulation(DummyParentOr<ChordRest> parent, ElementType type = ElementType::ARTICULATION);
    Articulation(ElementType type, const Articulation &);

private:

    void setup_show_on_tab_styles();

    enum struct AnchorGroup : unsigned char { ARTICULATION, LUTE_FINGERING, OTHER };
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
} // namespace engrave::score

export namespace engrave::score {

struct Ornament final : Articulation {
    friend struct TxTraits<Ornament>;
private:
    Ornament(Ornament &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::ORNAMENT)

public:
    Ornament(DummyParentOr<ChordRest> parent);

    Ornament(const Ornament &o);
    ~Ornament();

    inline void clear_dom_links_for_tx() noexcept {
        cue_note_chord_ = {};
        notes_above_and_below_ = {};
        accidentals_above_and_below_ = {};
        trill_old_compat_accidental_ = {};
        EngravingItem::clear_dom_links_for_tx();
    }

    static SymId from_trill_type(TrillType trill_type);

    PropertyValue get_property_impl(Pid property_id) const;
    Sid get_property_style_impl(Pid property_id) const;
    PropertyValue property_default_impl(Pid id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &v);

    bool has_interval_above() const;
    bool has_interval_below() const;
    bool has_full_interval_choice() const;
    bool show_cue_note() const;

    void compute_notes_above_and_below(AccidentalState *acc_state);

    void scan_elements_impl(loia::FnRef<void(const EngravingItem *)> func) const;

    void remove_impl(EngravingItem *e);

    inline Chord *cue_note_chord() const noexcept { return resolve_dom_handle(score_, cue_note_chord_); }

    inline ChordId cue_note_chord_id() const noexcept { return cue_note_chord_; }

    void set_cue_note_chord(Chord *c);

    void set_note_above(Note *n);

    inline DomHandleRange<Accidental> accidentals_above_and_below() const noexcept {
        return DomHandleRange<Accidental>(
            score_, loia::Span<const AccidentalId>(accidentals_above_and_below_.data(), accidentals_above_and_below_.size()));
    }

    inline Accidental *accidental_above() const noexcept { return resolve_dom_handle(score_, accidentals_above_and_below_[0]); }

    inline Accidental *accidental_below() const noexcept { return resolve_dom_handle(score_, accidentals_above_and_below_[1]); }

    void set_accidental_above(Accidental *a);

    void set_accidental_below(Accidental *a);

    void set_trill_old_compat_accidental(Accidental *a);

    inline Note *note_above() const noexcept { return resolve_dom_handle(score_, notes_above_and_below_[0]); }

    inline Note *note_below() const noexcept { return resolve_dom_handle(score_, notes_above_and_below_[1]); }

    void set_track_impl(track_idx_t val);

    inline void set_show_cue_note(AutoOnOff show) {
        before_write();
        show_cue_note_ = show;
    }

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
} // namespace engrave::score

export namespace engrave::score {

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
    friend struct TxTraits<Tapping>;
protected:
    Tapping(Tapping &&) noexcept = default;

private:
    DECLARE_CLASSOF(ElementType::TAPPING)

public:
    Tapping(const Tapping &);
    ~Tapping();

    AuthoredOverrideTable authored_overrides;

    struct LayoutData : public Articulation::LayoutData {
        ~LayoutData();
        loia::Optional<TappingHalfSlurData> half_slur_above;
        loia::Optional<TappingHalfSlurData> half_slur_below;
        loia::Optional<Spatium> effective_min_distance;
        TappingText *tapping_text = nullptr;
    };
    DECLARE_LAYOUTDATA_METHODS(Tapping)

    inline TappingHand hand() const { return hand_; }

    inline void set_hand(TappingHand h) {
        before_write();
        hand_ = h;
    }

    inline TappingText *text() const { return is_layout_data_current() ? ldata()->tapping_text : nullptr; }

    inline void set_text(TappingText *text) { mutldata()->tapping_text = text; }

    inline void set_text(TappingText *text, rendering::score::LayoutDataStore &store) const { store.mut_data(*this)->tapping_text = text; }

    inline const TappingHalfSlurData *half_slur_above() const {
        if (!is_layout_data_current()) return nullptr;
        const auto &opt = ldata()->half_slur_above;
        return opt ? &*opt : nullptr;
    }

    inline TappingHalfSlurData *mut_half_slur_above() {
        auto &opt = mutldata()->half_slur_above;
        return opt ? &*opt : nullptr;
    }

    inline TappingHalfSlurData *mut_half_slur_above(rendering::score::LayoutDataStore &store) const {
        auto &opt = store.mut_data(*this)->half_slur_above;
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

    inline TappingHalfSlurData *mut_half_slur_below(rendering::score::LayoutDataStore &store) const {
        auto &opt = store.mut_data(*this)->half_slur_below;
        return opt ? &*opt : nullptr;
    }

    LHTappingShowItems lh_show_items() const;

    void style_changed_impl();

    double mag_impl() const;

protected:
    friend struct engrave::score::Factory;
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
    friend struct TxTraits<TappingText>;
private:
    TappingText(TappingText &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::TAPPING_TEXT)

public:
    explicit TappingText(Tapping *parent);
    TappingText(const Tapping *parent = nullptr);
    TappingText(const TappingText &t);

    inline Tapping *tapping() const { return to_tapping(ownership_parent()); }

    Color cur_color_impl() const;
};
} // namespace engrave::score

export namespace engrave::score {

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

    inline void set_sym_id(SymId id) {
        before_write();
        sym_id_ = id;
    }

    inline SymId sym_id() const { return sym_id_; }

    inline double pause() const { return pause_; }

    inline void set_pause(double v) {
        before_write();
        pause_ = v;
    }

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
} // namespace engrave::score

export namespace engrave::score {

struct Dyn {
    DynamicType type = DynamicType::OTHER;
    int velocity = -1; // associated midi velocity (0-127, -1 = none)
    int change_in_velocity = 0;
    bool accent = 0; // if true add velocity to current chord velocity
};

//-----------------------------------------------------------------------------
//   @@ Dynamic
///    dynamics marker; determines midi velocity
//
//   @P range  enum (Dynamic.STAFF, .PART, .SYSTEM)
//-----------------------------------------------------------------------------

struct Dynamic final : TextBase {
    friend struct TxTraits<Dynamic>;
private:
    Dynamic(Dynamic &&) noexcept = default;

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

    inline void set_dynamic_type(DynamicType val) {
        before_write();
        dynamic_type_ = val;
    }

    void set_dynamic_type(const loia::String &);
    void set_plain_text_impl(PlainText text);

    inline DynamicType dynamic_type() const { return dynamic_type_; }

    void reset_impl();

    inline void set_velocity(int v) {
        before_write();
        velocity_ = v;
    }

    int velocity() const;

    int change_in_velocity() const;
    void set_change_in_velocity(int val);
    Fraction velocity_change_length(BeatsPerSecond tempo) const;
    bool is_velocity_change_available() const;

    inline DynamicSpeed vel_change_speed() const { return vel_change_speed_; }

    inline void set_vel_change_speed(DynamicSpeed val) {
        before_write();
        vel_change_speed_ = val;
    }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid id) const;
    Sid get_property_style_impl(Pid) const;

    static StyledText dynamic_text(DynamicType t);
    static SymId letter_symbol(char);
    static char symbol_letter(SymId);
    static DynamicType classify(StyledText &);
    void set_dynamic_text(StyledText);

    inline bool has_custom_text() const { return dynamic_text(dynamic_type_) != styled_text(); }

    Expression *snapped_expression();
    SnapNode find_snap_before_hairpin_across_system_break() const;

    inline bool play_dynamic() const { return play_dynamic_; }

    inline void set_play_dynamic(bool v) {
        before_write();
        play_dynamic_ = v;
    }

    static int dynamic_velocity(DynamicType t);

    static inline const loia::Vec<Dyn> &dynamic_list() { return ::engrave::score::Dynamic::dyn_list; }

    inline bool size_is_spatium_dependent_impl() const { return true; }

    Hairpin *left_hairpin() const;

    Hairpin *right_hairpin() const;

    HairpinId left_hairpin_id() const;

    HairpinId right_hairpin_id() const;

    bool has_left_grip() const;
    bool has_right_grip() const;

    inline void reset_left_drag_offset() {
        before_write();
        left_drag_offset_ = 0.0;
    }

    inline void reset_right_drag_offset() {
        before_write();
        right_drag_offset_ = 0.0;
    }

    inline double left_drag_offset() const { return left_drag_offset_; }

    inline double right_drag_offset() const { return right_drag_offset_; }

    void find_adjacent_hairpins();

    Shape sym_shape_with_cutouts_impl(SymId id) const;

    static Dyn dyn_info(DynamicType type);

private:

    M_PROPERTY(bool, avoid_bar_lines, set_avoid_bar_lines)
    M_PROPERTY(bool, center_on_notehead, set_center_on_notehead)

    DynamicType dynamic_type_ = DynamicType::OTHER;
    bool play_dynamic_ = true;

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
} // namespace engrave::score

export namespace engrave::score {

struct Expression final : TextBase {
    friend struct TxTraits<Expression>;
private:
    Expression(Expression &&) noexcept = default;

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

    Dynamic *snapped_dynamic();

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
} // namespace engrave::score

export namespace engrave::score {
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

    inline void set_embel_type(EmbellishmentType val) {
        before_write();
        embel_type_ = val;
    }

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
} // namespace engrave::score

export namespace engrave::score {

//---------------------------------------------------------
//   @@ Bend
//---------------------------------------------------------

/**********************************************************
 *    OBSOLETE CLASS
 *    Used to represent bends before version 4.2. Now
 *    replaced by the GuitarBend class.
 *********************************************************/

enum struct BendType : unsigned char { BEND = 0, BEND_RELEASE, BEND_RELEASE_BEND, PREBEND, PREBEND_RELEASE, CUSTOM };

struct Bend final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::BEND)

public:
    inline Note *note() const { return to_note(ownership_parent()); }

    static const char *label[13];
    static loia::String pitch_label(int pitch);

    inline PitchValues &points() { return points_; }

    inline const PitchValues &points() const { return points_; }

    inline void add_point(const PitchValue &pv) {
        before_write();
        points_.push_back(pv);
    }

    inline void set_points(const PitchValues &p) {
        before_write();
        points_ = p;
    }

    inline bool play_bend() const { return play_bend_; }

    inline void set_play_bend(bool v) {
        before_write();
        play_bend_ = v;
    }

    inline loia::String font_face() const { return font_face_; }

    inline void set_font_face(loia::String f) {
        before_write();
        font_face_ = f;
    }

    inline double font_size() const { return font_size_; }

    inline void set_font_size(double s) {
        before_write();
        font_size_ = s;
    }

    inline FontStyle font_style() const { return font_style_; }

    inline void set_font_style(FontStyle s) {
        before_write();
        font_style_ = s;
    }

    inline Spatium line_width() const { return line_width_; }

    inline void set_line_width(Spatium w) {
        before_write();
        line_width_ = w;
    }

    engrave::base::draw::Font font(double) const;

    // property methods
    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

    struct LayoutData : public EngravingItem::LayoutData {
        // cache
        PointF note_pos;
        double note_width = 0.0;
        double note_height = 0.0;
    };
    DECLARE_LAYOUTDATA_METHODS(Bend)

private:
    friend struct Factory;

    Bend(DummyParentOr<Note> parent);

    BendType parse_bend_type_from_curve() const;
    void update_points_by_bend_type(const BendType bend_type);

    bool play_bend_ = true;
    PitchValues points_;

    loia::String font_face_;
    double font_size_ = 0.0;
    FontStyle font_style_ = FontStyle::UNDEFINED;
    Spatium line_width_;
};

inline Bend *to_bend(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_bend());
    return static_cast<Bend *>(e);
}

inline const Bend *to_bend(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_bend());
    return static_cast<const Bend *>(e);
}
} // namespace engrave::score

export namespace engrave::score {
//---------------------------------------------------------
//   @@ TremoloBar
//
//   @P userMag    double
//   @P lineWidth  double
//   @P play       bool         play tremolo bar
//---------------------------------------------------------

enum struct TremoloBarType : unsigned char { DIP = 0, DIVE, RELEASE_UP, INVERTED_DIP, RETURN, RELEASE_DOWN, CUSTOM };

struct TremoloBar final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::TREMOLOBAR)

public:

    inline PitchValues &points() { return points_; }

    inline const PitchValues &points() const { return points_; }

    inline void set_points(const PitchValues &p) {
        before_write();
        points_ = p;
    }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

    inline double user_mag() const { return user_mag_; }

    inline void set_user_mag(double m) {
        before_write();
        user_mag_ = m;
    }

    inline void set_line_width(Spatium v) {
        before_write();
        lw_ = v;
    }

    inline Spatium line_width() const { return lw_; }

    inline bool play() const { return play_; }

    inline void set_play(bool val) {
        before_write();
        play_ = val;
    }

    struct LayoutData : public EngravingItem::LayoutData {
        PolygonF polygon;
    };
    DECLARE_LAYOUTDATA_METHODS(TremoloBar)

private:

    friend struct Factory;
    TremoloBar(DummyParentOr<EngravingItem> parent);

    TremoloBarType parse_tremolo_bar_type_from_curve(const PitchValues &curve) const;
    void update_points_by_tremolo_bar_type(const TremoloBarType type);

    Spatium lw_;
    double user_mag_ = 1.0; // allowed 0.1 - 10.0
    bool play_ = true;

    PitchValues points_;
};

inline TremoloBar *to_tremolo_bar(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_tremolo_bar());
    return static_cast<TremoloBar *>(e);
}

inline const TremoloBar *to_tremolo_bar(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_tremolo_bar());
    return static_cast<const TremoloBar *>(e);
}
} // namespace engrave::score

export namespace engrave::score {
struct Capo final : StaffTextBase {
private:
    DECLARE_CLASSOF(ElementType::CAPO)

public:
    Capo(DummyParentOr<Segment> parent, TextStyleType text_style_type = TextStyleType::STAFF);

    PropertyValue get_property_impl(Pid id) const;
    PropertyValue property_default_impl(Pid id) const;
    bool set_property_impl(Pid id, const PropertyValue &val);

    const CapoParams &params() const;
    void set_params(const CapoParams &params);

    bool should_automatically_generate_text() const;
    loia::String generate_text(loia::usize string_count) const;

    void added_impl();
    void removed_impl();

private:
    CapoParams params_;
    bool should_automatically_generate_text_ = true;
};

inline Capo *to_capo(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_capo());
    return static_cast<Capo *>(e);
}

inline const Capo *to_capo(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_capo());
    return static_cast<const Capo *>(e);
}
} // namespace engrave::score

export namespace engrave::score {
enum struct PedalPosition : unsigned char {
    FLAT,
    NATURAL,
    SHARP,

    UNSET // Only used in setDiagramText to represent the beginning of a score
};

// Use for indexes of _pedalState
enum HarpStringType : unsigned char { D, C, B, E, F, G, A };

// Number of strings per octave on a harp
inline constexpr int harp_string_no = 7;

struct HarpPedalDiagram final : TextBase {
    friend struct TxTraits<HarpPedalDiagram>;
private:
    HarpPedalDiagram(HarpPedalDiagram &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::HARP_DIAGRAM)

public:
    HarpPedalDiagram(DummyParentOr<Segment> parent);
    HarpPedalDiagram(const HarpPedalDiagram &h);

    inline Segment *segment() const { return (Segment *) ownership_parent(); }

    inline Measure *measure() const { return (Measure *) ownership_parent()->ownership_parent(); }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &v);
    PropertyValue property_default_impl(Pid id) const;

    void set_is_diagram(bool diagram);

    inline bool is_diagram() const { return is_diagram_; }

    inline loia::Array<PedalPosition, ::engrave::score::harp_string_no> get_pedal_state() const { return pedal_state_; }

    void set_pedal_state(loia::Array<PedalPosition, ::engrave::score::harp_string_no> state);

    void set_pedal(HarpStringType harp_string, PedalPosition pedal);

    void set_playable_tpcs();

    StyledText diagram_content() const;

    inline loia::String create_diagram_text() const { return serialize_rich_text_xml(diagram_content()); }

    void update_diagram_text();

    bool is_tpc_playable(int tpc);

    inline const loia::FlatSet<int> &playable_tpcs() const { return playable_tpcs_; }

private:

    loia::Array<PedalPosition, ::engrave::score::harp_string_no> pedal_state_;

    loia::FlatSet<int> playable_tpcs_;

    bool is_diagram_ = true;
};

inline HarpPedalDiagram *to_harp_pedal_diagram(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_harp_pedal_diagram());
    return static_cast<HarpPedalDiagram *>(e);
}

inline const HarpPedalDiagram *to_harp_pedal_diagram(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_harp_pedal_diagram());
    return static_cast<const HarpPedalDiagram *>(e);
}
} // namespace engrave::score

export namespace engrave::score {
struct PlayTechAnnotation final : StaffTextBase {
private:
    DECLARE_CLASSOF(ElementType::PLAYTECH_ANNOTATION)

public:
    PlayTechAnnotation(DummyParentOr<Segment> parent, PlayingTechniqueType technique_type = PlayingTechniqueType::NATURAL,
                       TextStyleType tid = TextStyleType::STAFF);

    PlayingTechniqueType technique_type() const;
    void set_technique_type(const PlayingTechniqueType technique_type);

    inline bool play_play_tech_annotation() const { return play_play_tech_annotation_; }

    inline void set_play_play_tech_annotation(bool play) {
        before_write();
        play_play_tech_annotation_ = play;
    }

    bool is_handbells_symbol() const;

    PropertyValue get_property_impl(Pid id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &val);
    PropertyValue property_default_impl(Pid id) const;

private:
    PlayingTechniqueType technique_type_ = PlayingTechniqueType::UNDEFINED;
    bool play_play_tech_annotation_ = true;
};

inline PlayTechAnnotation *to_play_tech_annotation(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_play_tech_annotation());
    return static_cast<PlayTechAnnotation *>(e);
}

inline const PlayTechAnnotation *to_play_tech_annotation(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_play_tech_annotation());
    return static_cast<const PlayTechAnnotation *>(e);
}
} // namespace engrave::score

export namespace engrave::score {
struct SoundFlag final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::SOUND_FLAG)

public:
    explicit SoundFlag(DummyParentOr<EngravingItem> parent);

    PropertyValue get_property_impl(Pid id) const;
    bool set_property_impl(Pid id, const PropertyValue &value);
    PropertyValue property_default_impl(Pid id) const;

    using PresetCodes = loia::Vec<loia::String>;
    using PlayingTechniqueCode = loia::String;

    const PresetCodes &sound_presets() const;
    void set_sound_presets(const PresetCodes &sound_presets);

    const PlayingTechniqueCode &playing_technique() const;
    void set_playing_technique(const PlayingTechniqueCode &technique);

    bool play() const;
    void set_play(bool play);

    bool apply_to_all_staves() const;
    void set_apply_to_all_staves(bool apply);

private:
    PresetCodes sound_presets_;
    PlayingTechniqueCode playing_technique_;

    bool play_ = true;
    bool apply_to_all_staves_ = true;
};

inline SoundFlag *to_sound_flag(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_sound_flag());
    return static_cast<SoundFlag *>(e);
}

inline const SoundFlag *to_sound_flag(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_sound_flag());
    return static_cast<const SoundFlag *>(e);
}
} // namespace engrave::score

export namespace engrave::score {
//-----------------------------------------------------------------------------
//   @@ Sticking
///    Drum sticking
//-----------------------------------------------------------------------------

struct Sticking final : TextBase {
private:
    DECLARE_CLASSOF(ElementType::STICKING)

    friend struct PropertyDispatch;
    PropertyValue property_default_impl(Pid id) const;

public:
    Sticking(DummyParentOr<Segment> parent);

    inline Segment *segment() const { return (Segment *) ownership_parent(); }

    inline Measure *measure() const { return (Measure *) ownership_parent()->ownership_parent(); }
};

inline Sticking *to_sticking(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_sticking());
    return static_cast<Sticking *>(e);
}

inline const Sticking *to_sticking(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_sticking());
    return static_cast<const Sticking *>(e);
}
} // namespace engrave::score

export namespace engrave::score {
struct StringTunings final : StaffTextBase {
    friend struct TxTraits<StringTunings>;
private:
    StringTunings(StringTunings &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::STRING_TUNINGS)

public:
    explicit StringTunings(DummyParentOr<Segment> parent, TextStyleType text_style_type = TextStyleType::STRING_TUNINGS);
    StringTunings(const StringTunings &s);

    PropertyValue get_property_impl(Pid id) const;
    PropertyValue property_default_impl(Pid id) const;
    bool set_property_impl(Pid id, const PropertyValue &val);

    const StringData *string_data() const;
    void set_string_data(const StringData &string_data);

    const loia::String &preset() const;
    void set_preset(const loia::String &preset);

    const loia::Vec<string_idx_t> &visible_strings() const;
    void set_visible_strings(const loia::Vec<string_idx_t> &visible_strings);

    StyledText generate_text() const;
    bool no_string_visible() const;

    void trigger_layout_impl();

private:

    loia::String preset_;
    loia::Vec<string_idx_t> visible_strings_;
    StringData string_data_;

    loia::Optional<int> strings_number_;
};

inline StringTunings *to_string_tunings(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_string_tunings());
    return static_cast<StringTunings *>(e);
}

inline const StringTunings *to_string_tunings(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_string_tunings());
    return static_cast<const StringTunings *>(e);
}
} // namespace engrave::score
