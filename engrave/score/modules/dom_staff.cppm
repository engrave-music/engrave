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

export module engrave.score.dom:staff;

import loia;
import engrave.base;
import engrave.draw;
import engrave.mpe;
import engrave.score.types;
import :fwd;
import :infra_id;
import :infra_geom;
import :infra_pool;
import :infra_rhythm;
import :infra_staff;
import :object;
import :item_bases;
import :measure;

/**
 \file
 Definition of classes Clef
*/

export namespace engrave::score {

inline const int no_clef = -1000;

///   Info about a clef.

struct ClefInfo {
    static const ClefInfo clef_table[];

    ClefType type_ = ClefType::INVALID;
    int line_ = 0;         ///< Line positioning on the staff
    int pitch_offset_ = 0; ///< Pitch offset for line 0.
    signed char lines_[14];
    SymId sym_id_ = SymId::NO_SYM;
    StaffGroup staff_group_ = StaffGroup::STANDARD;

    static inline int line(ClefType t) { return ::engrave::score::ClefInfo::clef_table[int(t)].line_; }

    static inline int pitch_offset(ClefType t) { return ::engrave::score::ClefInfo::clef_table[int(t)].pitch_offset_; }

    static inline SymId sym_id(ClefType t) { return ::engrave::score::ClefInfo::clef_table[int(t)].sym_id_; }

    static inline const signed char *lines(ClefType t) { return ::engrave::score::ClefInfo::clef_table[int(t)].lines_; }

    static inline StaffGroup staff_group(ClefType t) { return ::engrave::score::ClefInfo::clef_table[int(t)].staff_group_; }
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

    inline void set_show_courtesy(bool v) {
        before_write();
        show_courtesy_ = v;
    }

    Clef *other_clef();

    ClefType clef_type() const;
    ClefType display_clef_type(bool *compatible = nullptr) const;
    void set_clef_type(ClefType i);

    inline bool is_courtesy() const { return is_courtesy_; }

    inline void set_is_courtesy(const bool v) {
        before_write();
        is_courtesy_ = v;
    }

    inline void set_for_instrument_change(bool for_instrument_change) {
        before_write();
        for_instrument_change_ = for_instrument_change;
    }

    inline bool for_instrument_change() const { return for_instrument_change_; }

    inline ClefTypeList clef_type_list() const { return clef_types_; }

    inline ClefType concert_clef() const { return clef_types_.concert_clef; }

    inline ClefType transposing_clef() const { return clef_types_.transposing_clef; }

    void set_concert_clef(ClefType val);
    void set_transposing_clef(ClefType val);

    inline void set_clef_type(const ClefTypeList &ctl) {
        before_write();
        record_timeline_write(*this);
        clef_types_ = ctl;
    }

    void spatium_changed_impl(double old_value, double new_value);

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid id) const;

    void clear();

    void change_clef_to_barline_pos(ClefToBarlinePosition new_pos);

    void change_property_impl(Pid id, const PropertyValue &v, PropertyFlags ps);

    inline ClefToBarlinePosition clef_to_barline_position() const { return clef_to_barline_position_; }

    inline void set_clef_to_barline_position(ClefToBarlinePosition val) {
        before_write();
        clef_to_barline_position_ = val;
    }

    bool is_header() const;

    inline bool is_trailer() const { return LayoutReadBarrier::active() ? false : ldata()->is_trailer; }

    inline void set_is_trailer(bool val) { mutldata()->is_trailer = val; }

    inline void set_is_trailer(bool val, rendering::score::LayoutDataStore &store) const { store.mut_data(*this)->is_trailer = val; }

    bool is_mid_measure_clef() const;

    void manage_exclusion_from_parts_impl(bool exclude);

    struct LayoutData : public EngravingItem::LayoutData {
        SymId sym_id = SymId::NO_SYM;
        loia::Optional<bool> effective_small;
        bool is_trailer = false;
    };
    DECLARE_LAYOUTDATA_METHODS(Clef)

private:

    friend struct Factory;
    Clef(DummyParentOr<Segment> parent);

    bool show_courtesy_ = true;
    bool is_small_ = false;
    bool for_instrument_change_ = false;
    bool is_courtesy_ = false;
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
} // namespace engrave::score

export namespace engrave::score {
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
} // namespace engrave::score

export namespace engrave::score {

struct KeySig final : EngravingItem {
    friend struct TxTraits<KeySig>;
private:
    KeySig(KeySig &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::KEYSIG)

    M_PROPERTY2(bool, is_courtesy, set_is_courtesy, false)

public:

    double mag_impl() const;

    void set_key(Key concert_key, Key transposed_key);
    void set_key(Key concert_key);

    inline Segment *segment() const { return (Segment *) ownership_parent(); }

    inline Measure *measure() const { return ownership_parent() ? (Measure *) ownership_parent()->ownership_parent() : nullptr; }

    inline Key key() const { return sig_.key(); }

    inline Key concert_key() const { return sig_.concert_key(); }

    inline const loia::Vec<CustDef> &custom_key_defs() const { return sig_.custom_key_defs(); }

    inline int deg_in_key(int degree) const { return sig_.deg_in_key(degree); }

    inline SymId sym_in_key(SymId sym, int degree) const { return sig_.sym_in_key(sym, degree); }

    inline bool is_custom() const { return sig_.custom(); }

    inline bool is_atonal() const { return sig_.is_atonal(); }

    bool is_change() const;

    inline const KeySigEvent &key_sig_event() const { return sig_; }

    bool operator==(const KeySig &) const;
    void change_key_sig_event(const KeySigEvent &);

    inline void set_key_sig_event(const KeySigEvent &e) {
        before_write();
        record_timeline_write(*this);
        sig_ = e;
    }

    inline bool show_courtesy() const { return show_courtesy_; }

    inline void set_show_courtesy(bool v) {
        before_write();
        show_courtesy_ = v;
    }

    inline KeyMode mode() const { return sig_.mode(); }

    inline void set_mode(KeyMode v) {
        before_write();
        sig_.set_mode(v);
    }

    inline JianpuNumbering jianpu_numbering() const { return sig_.jianpu_numbering(); }

    inline void set_jianpu_numbering(JianpuNumbering v) {
        before_write();
        sig_.set_jianpu_numbering(v);
    }

    inline Key jianpu_tonic_key() const { return sig_.jianpu_tonic_key(); }

    inline void set_jianpu_tonic_key(Key v) {
        before_write();
        sig_.set_jianpu_tonic_key(v);
    }

    inline KeyMode jianpu_tonic_mode() const { return sig_.jianpu_tonic_mode(); }

    inline void set_jianpu_tonic_mode(KeyMode v) {
        before_write();
        sig_.set_jianpu_tonic_mode(v);
    }

    PointF staff_offset_impl() const;

    inline bool hide_naturals() const { return hide_naturals_; }

    inline void set_hide_naturals(bool hide) {
        before_write();
        hide_naturals_ = hide;
    }

    inline void set_for_instrument_change(bool for_instrument_change) {
        before_write();
        sig_.set_for_instrument_change(for_instrument_change);
    }

    inline bool for_instrument_change() const { return sig_.for_instrument_change(); }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    void change_property_impl(Pid id, const PropertyValue &v, PropertyFlags ps);
    PropertyValue property_default_impl(Pid id) const;
    EngravingObject *property_delegate_impl(Pid) const;

    struct LayoutData : public EngravingItem::LayoutData {
        loia::Vec<KeySym> key_symbols;
        loia::String jianpu_label; // drawn instead of key_symbols on a Jianpu staff, e.g. "1=C"
    };
    DECLARE_LAYOUTDATA_METHODS(KeySig)

private:
    friend struct TxAccess;
    friend struct Factory;
    friend struct CloneDispatch;

    KeySig(DummyParentOr<Segment>);
    KeySig(const KeySig &);

    void add_layout(SymId sym, int line);

    bool show_courtesy_;
    bool hide_naturals_; // used in layout to override score style (needed for the Continuous panel)
    KeySigEvent sig_;
};

inline KeySig *to_key_sig(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_key_sig());
    return static_cast<KeySig *>(e);
}

inline const KeySig *to_key_sig(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_key_sig());
    return static_cast<const KeySig *>(e);
}
} // namespace engrave::score

export namespace engrave::score {

enum struct TimeSigType : unsigned char {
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

    inline void set_time_sig_type(TimeSigType type) {
        before_write();
        time_sig_type_ = type;
    }

    bool operator==(const TimeSig &) const;

    double mag_impl() const;

    inline Fraction sig() const { return sig_; }

    void set_sig(const Fraction &f, TimeSigType st = TimeSigType::NORMAL);

    inline int numerator() const { return sig_.numerator(); }

    inline int denominator() const { return sig_.denominator(); }

    inline Fraction stretch() const { return stretch_; }

    inline void set_stretch(const Fraction &s) {
        before_write();
        record_rhythm_write(*this);
        stretch_ = s;
    }

    inline int numerator_stretch() const { return stretch_.numerator(); }

    inline int denominator_stretch() const { return stretch_.denominator(); }

    inline Segment *segment() const { return (Segment *) ownership_parent(); }

    inline Measure *measure() const { return (Measure *) ownership_parent()->ownership_parent(); }

    inline bool show_courtesy_sig() const { return show_courtesy_sig_; }

    inline void set_show_courtesy_sig(bool v) {
        before_write();
        show_courtesy_sig_ = v;
    }

    inline const loia::String &numerator_string() const { return numerator_string_; }

    void set_numerator_string(const loia::String &);

    inline const loia::String &denominator_string() const { return denominator_string_; }

    void set_denominator_string(const loia::String &);

    inline bool large_parentheses() const { return large_parentheses_; }

    inline void set_large_parentheses(bool v) {
        before_write();
        large_parentheses_ = v;
    }

    void set_from(const TimeSig *);

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid id) const;

    inline const Groups &groups() const { return groups_; }

    inline void set_groups(const Groups &e) {
        before_write();
        groups_ = e;
    }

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

    inline void set_scale(const ScaleF &s) {
        before_write();
        scale_ = s;
    } // TODO: think about what to do with this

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
} // namespace engrave::score

export namespace engrave::score {

inline constexpr int min_barline_fromto_dist = 2;
inline constexpr int min_barline_span_fromto = -2;

// bar line span for 1-line staves is special: goes from 2sp above the line to 2sp below the line;
inline constexpr int barline_span_1_linestaff_from = -4;
inline constexpr int barline_span_1_linestaff_to = 4;

// data for some preset bar line span types
inline constexpr int barline_span_tic_k1_from = -1;
inline constexpr int barline_span_tic_k1_to = -7;
inline constexpr int barline_span_tic_k2_from = -2;
inline constexpr int barline_span_tic_k2_to = -6;
inline constexpr int barline_span_shor_t1_from = 2;
inline constexpr int barline_span_shor_t1_to = -2;
inline constexpr int barline_span_shor_t2_from = 1;
inline constexpr int barline_span_shor_t2_to = -1;

//
//   @P barLineType  enum  (BarLineType.NORMAL, .DOUBLE, .START_REPEAT, .END_REPEAT, .BROKEN, .END, .END_START_REPEAT, .DOTTED)

struct BarLine final : EngravingItem {
    friend struct TxTraits<BarLine>;
private:
    BarLine(BarLine &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::BAR_LINE)

public:
    ~BarLine();

    inline void clear_dom_links_for_tx() noexcept {
        el_.clear();
        EngravingItem::clear_dom_links_for_tx();
    }

    BarLine &operator=(const BarLine &) = delete;

    void set_ownership_parent(DummyParentOr<Segment> parent);

    PointF canvas_pos_impl() const; ///< position in canvas coordinates
    PointF page_pos_impl() const;   ///< position in page coordinates

    void scan_elements_impl(loia::FnRef<void(const EngravingItem *)> func) const;
    void set_track_impl(track_idx_t t);
    void add_impl(EngravingItem *);
    void remove_impl(EngravingItem *);

    inline Segment *segment() const { return to_segment(ownership_parent()); }

    inline Measure *measure() const { return ownership_parent() ? to_measure(ownership_parent()->ownership_parent()) : nullptr; }

    inline void set_span_staff(const bool val) {
        before_write();
        span_staff_ = val;
    }

    inline void set_span_from(int val) {
        before_write();
        span_from_ = val;
    }

    inline void set_span_to(int val) {
        before_write();
        span_to_ = val;
    }

    void set_show_tips(bool val);

    inline bool span_staff() const {
        return (LayoutReadBarrier::active() || !is_layout_data_current()) ? span_staff_ : ldata()->span_staff.value_or(span_staff_);
    }

    inline int span_from() const {
        return (LayoutReadBarrier::active() || !is_layout_data_current()) ? span_from_ : ldata()->span_from.value_or(span_from_);
    }

    inline int span_to() const {
        return (LayoutReadBarrier::active() || !is_layout_data_current()) ? span_to_ : ldata()->span_to.value_or(span_to_);
    }

    bool show_tips() const;

    inline DomHandleRange<EngravingItem> el() const noexcept { return DomHandleRange<EngravingItem>(score_, el_.as_span()); }

    inline const loia::Vec<ItemId> &el_ids() const noexcept { return el_; }

    inline void set_bar_line_type(BarLineType i) {
        before_write();
        bar_line_type_ = i;
    }

    inline BarLineType bar_line_type() const { return bar_line_type_; }

    inline BarLineType display_bar_line_type() const {
        return LayoutReadBarrier::active() ? bar_line_type_ : ldata()->bar_line_type.value_or(bar_line_type_);
    }

    bool is_top() const;
    bool is_bottom() const;

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid property_id) const;
    void change_property_impl(Pid id, const PropertyValue &, PropertyFlags ps);
    EngravingObject *property_delegate_impl(Pid) const;

    inline void set_play_count(int play_count) {
        before_write();
        play_count_ = play_count;
    }

    inline int play_count() const { return play_count_; }

    PlayCountText *play_count_text() const;

    void style_changed_impl();

    void calc_y();
    void calc_y(rendering::score::LayoutDataStore &store) const;

    struct LayoutData : public EngravingItem::LayoutData {
        loia::Optional<BarLineType> bar_line_type;
        loia::Optional<bool> span_staff;
        loia::Optional<int> span_from;
        loia::Optional<int> span_to;
        double y1 = 0.0;
        double y2 = 0.0;
    };

    DECLARE_LAYOUTDATA_METHODS(BarLine)

private:

    friend struct TxAccess;
    friend struct Factory;
    friend struct CloneDispatch;
    BarLine(DummyParentOr<Segment> parent);
    BarLine(const BarLine &);

    bool span_staff_ = false; // span barline to next staff if true
    int span_from_ = 0;       // line number on start and end staves
    int span_to_ = 0;
    BarLineType bar_line_type_ = BarLineType::NORMAL;

    loia::Vec<ItemId> el_; ///< fermata or other articulations

    int play_count_ = -1; // For use during copy & paste
};

inline BarLine *to_bar_line(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_bar_line());
    return static_cast<BarLine *>(e);
}

inline const BarLine *to_bar_line(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_bar_line());
    return static_cast<const BarLine *>(e);
}
} // namespace engrave::score

export namespace engrave::score {

struct Ambitus final : EngravingItem {
    friend struct TxTraits<Ambitus>;
private:
    Ambitus(Ambitus &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::AMBITUS)

public:
    ~Ambitus();

    inline void clear_dom_links_for_tx() noexcept {
        top_accidental_ = {};
        bottom_accidental_ = {};
        EngravingItem::clear_dom_links_for_tx();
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

    inline int top_octave() const { return (top_pitch_ / ::engrave::score::pitch_delta_octave) - 1; }

    inline int bottom_octave() const { return (bottom_pitch_ / ::engrave::score::pitch_delta_octave) - 1; }

    inline int top_pitch() const { return top_pitch_; }

    inline int bottom_pitch() const { return bottom_pitch_; }

    inline int top_tpc() const { return top_tpc_; }

    inline int bottom_tpc() const { return bottom_tpc_; }

    Accidental *top_accidental() const;

    Accidental *bottom_accidental() const;

    inline AccidentalId top_accidental_id() const noexcept { return top_accidental_; }

    inline AccidentalId bottom_accidental_id() const noexcept { return bottom_accidental_; }

    inline void set_note_head_group(NoteHeadGroup val) {
        before_write();
        note_head_group_ = val;
    }

    inline void set_note_head_type(NoteHeadType val) {
        before_write();
        note_head_type_ = val;
    }

    inline void set_direction(DirectionH val) {
        before_write();
        direction_ = val;
    }

    inline void set_has_line(bool val) {
        before_write();
        has_line_ = val;
    }

    inline void set_line_width(Spatium val) {
        before_write();
        line_width_ = val;
    }

    void set_top_pitch(int val, bool apply_logic = true);
    void set_bottom_pitch(int val, bool apply_logic = true);
    void set_top_tpc(int val, bool apply_logic = true);
    void set_bottom_tpc(int val, bool apply_logic = true);

    // some utility functions
    inline Segment *segment() const { return (Segment *) ownership_parent(); }

    SymId note_head() const;
    double head_width() const;

    // re-implemented virtual functions
    void scan_elements_impl(loia::FnRef<void(const EngravingItem *)> func) const;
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

    friend struct TxAccess;
    friend struct Factory;
    friend struct CloneDispatch;
    Ambitus(DummyParentOr<Segment> parent);
    Ambitus(const Ambitus &a);

    void normalize();

    struct Ranges {
        int top_tpc = Tpc::TPC_INVALID;
        int bottom_tpc = Tpc::TPC_INVALID;
        int top_pitch = ::engrave::score::invalid_pitch;
        int bottom_pitch = ::engrave::score::max_pitch + 1;
    };

    Ranges estimate_ranges() const; // scan staff up to next section break and update range pitches

    NoteHeadGroup note_head_group_ = ::engrave::score::Ambitus::noteheadgroup_default;
    NoteHeadType note_head_type_ = ::engrave::score::Ambitus::noteheadtype_default;
    DirectionH direction_ = ::engrave::score::Ambitus::direction_default;
    bool has_line_ = ::engrave::score::Ambitus::hasline_default;
    Spatium line_width_;
    AccidentalId top_accidental_{};
    AccidentalId bottom_accidental_{};
    int top_pitch_ = ::engrave::score::invalid_pitch, bottom_pitch_ = ::engrave::score::invalid_pitch;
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
} // namespace engrave::score

export namespace engrave::score {

///    Global staff data not directly related to drawing.

struct Staff final : EngravingItem {
    friend struct TxTraits<Staff>;
private:
    Staff(Staff &&) noexcept = default;
public:


public:
    ~Staff();

    inline void clear_dom_links_for_tx() noexcept {
        part_ = {};
        timesigs_.clear();
        EngravingItem::clear_dom_links_for_tx();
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

    inline void set_default_clef_type(const ClefTypeList &l) {
        before_write();
        default_clef_type_ = l;
    }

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

    inline void set_cutaway(bool val) {
        before_write();
        cutaway_ = val;
    }

    inline bool show_if_entire_system_empty() const { return show_if_entire_system_empty_; }

    inline void set_show_if_entire_system_empty(bool val) {
        before_write();
        show_if_entire_system_empty_ = val;
    }

    inline bool hide_system_bar_line() const { return hide_system_bar_line_; }

    inline void set_hide_system_bar_line(bool val) {
        before_write();
        hide_system_bar_line_ = val;
    }

    inline AutoOnOff hide_when_empty() const { return hide_when_empty_; }

    inline void set_hide_when_empty(AutoOnOff v) {
        before_write();
        hide_when_empty_ = v;
    }

    inline AutoOnOff merge_matching_rests() const { return merge_matching_rests_; }

    inline void set_merge_matching_rests(AutoOnOff val) {
        before_write();
        merge_matching_rests_ = val;
    }

    bool should_merge_matching_rests() const;

    inline bool bar_line_span() const { return bar_line_span_; }

    inline int bar_line_from() const { return bar_line_from_; }

    inline int bar_line_to() const { return bar_line_to_; }

    inline void set_bar_line_span(const bool val) {
        before_write();
        bar_line_span_ = val;
    }

    inline void set_bar_line_from(int val) {
        before_write();
        bar_line_from_ = val;
    }

    inline void set_bar_line_to(int val) {
        before_write();
        bar_line_to_ = val;
    }

    double staff_height() const;
    double staff_height(const Fraction &tick) const;

    int channel(const Fraction &, voice_idx_t voice) const;

    inline void clear_channel_list(voice_idx_t voice) {
        before_write();
        channel_list_[voice].clear();
    }

    inline void insert_into_channel_list(voice_idx_t voice, const Fraction &tick, int channel_id) {
        before_write();
        channel_list_[voice].insert({tick.ticks(), channel_id});
    }

    SwingParameters swing(const Fraction &) const;

    inline void clear_swing_map() {
        before_write();
        swing_map_.clear();
    }

    inline void insert_into_swing_map(const Fraction &tick, SwingParameters sp) {
        before_write();
        swing_map_.insert({tick.ticks(), sp});
    }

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

    inline loia::u64 staff_type_entry(const Fraction &tick) const { return staff_type_list_->entry_at(tick.ticks()); }

    inline StaffType *resolve_staff_type(loia::u64 serial) { return staff_type_list_->resolve_entry(serial); }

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

    loia::Vec<Staff *> staff_list();
    loia::Vec<const Staff *> staff_list() const;
    const Staff *primary_staff() const;
    bool is_primary_staff() const;

    inline Spatium user_dist() const { return user_dist_; }

    inline void set_user_dist(Spatium val) {
        before_write();
        user_dist_ = val;
    }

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
    void trigger_layout_impl();
    void trigger_layout(const Fraction &tick);

    Staff *find_linked_in_score_impl(const Score *score);
    const Staff *find_linked_in_score_impl(const Score *score) const;

    inline Staff *find_linked_in_score(const Score *score) { return find_linked_in_score_impl(score); }

    inline const Staff *find_linked_in_score(const Score *score) const { return find_linked_in_score_impl(score); }

    track_idx_t get_linked_track_in_staff(const Staff *linked_staff, const track_idx_t strack) const;
    bool track_has_links_in_voice_zero(track_idx_t track) const;

    bool should_show_measure_numbers() const;

    bool is_last_of_score() const;
    bool is_system_object_staff() const;
    bool has_system_objects_below_bottom_staff() const;

    loia::String individual_staff_name_long(const Fraction &tick) const;
    loia::String individual_staff_name_short(const Fraction &tick) const;

private:

    friend struct TxAccess;
    friend struct CloneDispatch;
    friend struct Factory;
    Staff(Part *parent);
    Staff(const Staff &staff);

    double staff_mag(const StaffType *) const;

    friend struct Excerpt;
    void set_voice_visible(voice_idx_t voice, bool visible);
    void update_visibility_voices(const Staff *master_staff, const TracksMap &tracks);

    ID id_ = ::engrave::score::invalid_id;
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

    loia::Box<StaffTypeList> staff_type_list_ = loia::make_box<StaffTypeList>();

    loia::BTreeMap<int, int> channel_list_[::engrave::score::voices];
    loia::BTreeMap<int, SwingParameters> swing_map_;
    loia::BTreeMap<int, CapoParams> capo_map_;
    loia::BTreeMap<int, int> pitch_offset_map_;
    bool playback_voice_[::engrave::score::voices]{true, true, true, true};
    loia::Array<bool, ::engrave::score::voices> visibility_voices_{true, true, true, true};

    bool reflect_transposition_in_linked_tab_ = true;

    AutoOnOff show_measure_numbers_ = AutoOnOff::AUTO;
};

static_assert(sizeof(Staff) <= 640);

inline Staff *to_staff(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_staff());
    return static_cast<Staff *>(e);
}

inline const Staff *to_staff(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_staff());
    return static_cast<const Staff *>(e);
}
} // namespace engrave::score

export namespace engrave::score {

//---------------------------------------------------------
//   @@ StaffTypeChange
//---------------------------------------------------------

struct StaffTypeChange final : EngravingItem {
    friend struct TxTraits<StaffTypeChange>;
private:
    StaffTypeChange(StaffTypeChange &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::STAFFTYPE_CHANGE)

public:
    inline void clear_dom_links_for_tx() noexcept {
        attached_.reset();
        EngravingItem::clear_dom_links_for_tx();
    }

    inline bool owns_staff_type() const noexcept { return detached_.has_value(); }

    const StaffType *staff_type() const;
    StaffType *staff_type();
    void attach_staff_type(Staff &staff, const Fraction &tick);

    inline void set_detached_staff_type(const StaffType &st) {
        before_write();
        detached_ = st;
        attached_.reset();
    }

    inline double lw() const { return lw_; }

    inline Measure *measure() const { return to_measure(ownership_parent()); }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

private:

    friend struct TxAccess;
    friend struct CloneDispatch;
    friend struct MutationDispatch;
    friend struct Factory;
    StaffTypeChange(DummyParentOr<MeasureBase> parent);
    StaffTypeChange(const StaffTypeChange &);

    void spatium_changed_impl(double old_value, double new_value);

    loia::Optional<StaffType> detached_;
    loia::Optional<StaffTypeRef> attached_;
    double lw_ = 0.0;
};

inline StaffTypeChange *to_staff_type_change(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_staff_type_change());
    return static_cast<StaffTypeChange *>(e);
}

inline const StaffTypeChange *to_staff_type_change(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_staff_type_change());
    return static_cast<const StaffTypeChange *>(e);
}
} // namespace engrave::score

export namespace engrave::score {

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

    inline void set_bracket_span(loia::usize v) {
        before_write();
        bracket_span_ = v;
    }

    inline void set_bracket_type(BracketType v) {
        before_write();
        bracket_type_ = v;
    }

    inline staff_idx_t start_staff_idx() const { return start_staff_idx_; }

    inline void set_start_staff_idx(staff_idx_t staff_idx) {
        before_write();
        start_staff_idx_ = staff_idx;
    }

    const Staff *start_staff() const;

    inline loia::usize column() const { return column_; }

    inline void set_column(loia::usize v) {
        before_write();
        column_ = v;
    }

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
    staff_idx_t start_staff_idx_ = engrave::base::nidx;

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
} // namespace engrave::score
