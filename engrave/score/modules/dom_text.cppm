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

export module engrave.score.dom:text;

import loia;
import engrave;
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

    inline void set_layout_to_parent_width(bool v) {
        before_write();
        layout_to_parent_width_ = v;
    }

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
} // namespace engrave::score

export namespace engrave::score {
struct StaffText final : StaffTextBase {
    friend struct TxTraits<StaffText>;
private:
    StaffText(StaffText &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::STAFF_TEXT)

public:
    StaffText(DummyParentOr<Segment> parent, TextStyleType = TextStyleType::STAFF);
    StaffText(const StaffText &);
    ~StaffText();

    inline void clear_dom_links_for_tx() noexcept {
        sound_flag_ = {};
        EngravingItem::clear_dom_links_for_tx();
    }

    EngravingItem *linked_clone_impl();

    void scan_elements_impl(loia::FnRef<void(const EngravingItem *)> func) const;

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
} // namespace engrave::score

export namespace engrave::score {
//---------------------------------------------------------
//   SystemText
//---------------------------------------------------------

struct SystemText : StaffTextBase {
    friend struct TxTraits<SystemText>;
protected:
    SystemText(SystemText &&) noexcept = default;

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
} // namespace engrave::score

export namespace engrave::score {
//---------------------------------------------------------
//   MeasureNumberBase
///   The basic element making measure numbers.
///   Reimplemented by MMRestRange
//---------------------------------------------------------

struct MeasureNumberBase : TextBase {
    friend struct TxTraits<MeasureNumberBase>;
protected:
    MeasureNumberBase(MeasureNumberBase &&) noexcept = default;
public:

public:
    MeasureNumberBase(const ElementType &type, DummyParentOr<Measure> parent, TextStyleType = TextStyleType::DEFAULT);
    MeasureNumberBase(const MeasureNumberBase &other);

    inline Measure *measure() const { return to_measure(ownership_parent()); }
};
} // namespace engrave::score

export namespace engrave::score {
//---------------------------------------------------------
//   MeasureNumber
//---------------------------------------------------------

struct MeasureNumber : MeasureNumberBase {
    friend struct TxTraits<MeasureNumber>;
protected:
    MeasureNumber(MeasureNumber &&) noexcept = default;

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
} // namespace engrave::score

export namespace engrave::score {
enum struct MMRestRangeBracketType : unsigned char { BRACKETS, PARENTHESES, NONE };

struct MMRestRange : MeasureNumberBase {
    friend struct TxTraits<MMRestRange>;
protected:
    MMRestRange(MMRestRange &&) noexcept = default;

private:
    DECLARE_CLASSOF(ElementType::MMREST_RANGE)

    /// Bracketing: [18-24], (18-24) or 18-24
    M_PROPERTY(MMRestRangeBracketType, bracket_type, set_bracket_type)

public:
    MMRestRange(DummyParentOr<Measure> parent);
    MMRestRange(const MMRestRange &other);

    PropertyValue get_property_impl(Pid id) const;
    bool set_property_impl(Pid id, const PropertyValue &val);
};

inline MMRestRange *to_mm_rest_range(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_mm_rest_range());
    return static_cast<MMRestRange *>(e);
}

inline const MMRestRange *to_mm_rest_range(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_mm_rest_range());
    return static_cast<const MMRestRange *>(e);
}
} // namespace engrave::score

export namespace engrave::score {
//---------------------------------------------------------
//   @@ RehearsalMark
//---------------------------------------------------------

struct RehearsalMark final : TextBase {
private:
    DECLARE_CLASSOF(ElementType::REHEARSAL_MARK)

public:
    enum struct Type : unsigned char { MAIN = 0, ADDITIONAL };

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
} // namespace engrave::score

export namespace engrave::score {

struct PlayCountText final : TextBase {
private:
    DECLARE_CLASSOF(ElementType::PLAY_COUNT_TEXT)

public:
    inline Segment *segment() const { return to_segment(ownership_parent()); }

    BarLine *barline() const;

    inline const StyledText &play_count_custom_text() const { return play_count_custom_text_; }

    inline void set_play_count_custom_text(const loia::String &v) {
        before_write();
        play_count_custom_text_ = parse_rich_text_xml(v.view());
    }

    inline void set_play_count_text_setting(const AutoCustomHide &v) {
        before_write();
        play_count_text_setting_ = v;
    }

    inline AutoCustomHide play_count_text_setting() const { return play_count_text_setting_; }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid property_id) const;

private:
    friend struct Factory;
    PlayCountText(DummyParentOr<Segment> parent, TextStyleType tid = TextStyleType::REPEAT_PLAY_COUNT);

    AutoCustomHide play_count_text_setting_ = AutoCustomHide::AUTO;
    StyledText play_count_custom_text_;
};

inline PlayCountText *to_play_count_text(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_play_count_text());
    return static_cast<PlayCountText *>(e);
}

inline const PlayCountText *to_play_count_text(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_play_count_text());
    return static_cast<const PlayCountText *>(e);
}
} // namespace engrave::score

export namespace engrave::score {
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

    inline void set_instrument_name_role(InstrumentNameRole v) {
        before_write();
        instrument_name_role_ = v;
    }

    System *system() const;

    inline SysStaff *sys_staff() const { return sys_staff_; }

    inline void set_sys_staff(SysStaff *s) {
        before_write();
        sys_staff_ = s;
    }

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
        staff_idx_t end_idx_of_group_ = engrave::base::nidx; // one-after last spanned staff (for GROUP types)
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
} // namespace engrave::score

export namespace engrave::score {
struct StaveSharingLabel final : StaffTextBase {
private:
    DECLARE_CLASSOF(ElementType::STAVE_SHARING_LABEL)

public:
    StaveSharingLabel(DummyParentOr<Segment> parent, TextStyleType tid = TextStyleType::STAVE_SHARING);
};

inline StaveSharingLabel *to_stave_sharing_label(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_stave_sharing_label());
    return static_cast<StaveSharingLabel *>(e);
}

inline const StaveSharingLabel *to_stave_sharing_label(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_stave_sharing_label());
    return static_cast<const StaveSharingLabel *>(e);
}
} // namespace engrave::score

export namespace engrave::score {
enum struct TripletFeelType : unsigned char { NONE, TRIPLET_8TH, TRIPLET_16TH, DOTTED_8TH, DOTTED_16TH, SCOTTISH_8TH, SCOTTISH_16TH };

//---------------------------------------------------------
//   TripletFeel
//---------------------------------------------------------

struct TripletFeel final : SystemText {
    friend struct TxTraits<TripletFeel>;
private:
    TripletFeel(TripletFeel &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::TRIPLET_FEEL)

public:
    TripletFeel(DummyParentOr<Segment> parent, TripletFeelType triplet_fill_type = TripletFeelType::NONE);
    TripletFeel(const TripletFeel &tf);
    void set_triplet_property();

    inline TripletFeelType get_triplet_feel_type() const { return triplet_feel_type_; }

    PropertyValue property_default_impl(Pid property_id) const;
    Sid get_property_style_impl(Pid id) const;

private:

    constexpr static int eight_division = 2;
    constexpr static int sixteenth_division = 4;
    constexpr static int triplet_ratio = 66;
    constexpr static int dotted_ratio = 75;
    constexpr static int scottish_ratio = 25;
    constexpr static int zero_ratio = 0;

    TripletFeelType triplet_feel_type_ = TripletFeelType::NONE;
};

inline TripletFeel *to_triplet_feel(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_triplet_feel());
    return static_cast<TripletFeel *>(e);
}

inline const TripletFeel *to_triplet_feel(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_triplet_feel());
    return static_cast<const TripletFeel *>(e);
}
} // namespace engrave::score

export namespace engrave::score {
enum struct TempoTextType : signed char {
    NORMAL,
    A_TEMPO,
    TEMPO_PRIMO,
};

struct TempoBeat {
    DurationType beat_unit = DurationType::V_QUARTER;
    loia::u8 dots = 0;
};

struct TempoMark {
    DurationType beat_unit = DurationType::V_QUARTER;
    loia::u8 dots = 0;
    loia::Optional<double> rate_bpm;
    loia::Optional<TempoBeat> relative;
    loia::Optional<loia::String> display;
    bool follow_text = false;
};

//-------------------------------------------------------------------
//   @@ TempoText
///    Tempo marker which determines the midi tempo.
//
//   @P tempo       float     tempo in quarter notes (crochets) per second
//   @P followText  bool      determine tempo from text
//-------------------------------------------------------------------

struct TempoText final : TextBase {
private:
    DECLARE_CLASSOF(ElementType::TEMPO_TEXT)

public:
    TempoText(DummyParentOr<Segment> parent);

    inline Segment *segment() const { return to_segment(ownership_parent()); }

    inline Measure *measure() const { return to_measure(ownership_parent()->ownership_parent()); }

    inline TempoTextType tempo_text_type() const { return tempo_text_type_; }

    void set_tempo_text_type(TempoTextType);

    BeatsPerSecond tempo() const;
    double tempo_bpm() const;
    void set_tempo(BeatsPerSecond v);

    inline bool is_relative() const { return is_relative_; }

    inline void set_relative(double v) {
        before_write();
        is_relative_ = true;
        relative_ = v;
    }

    inline double relative_value() const { return relative_; }

    inline bool is_normal() const { return tempo_text_type_ == TempoTextType::NORMAL; }

    inline void set_normal() {
        before_write();
        set_tempo_text_type(TempoTextType::NORMAL);
    }

    inline bool is_a_tempo() const { return tempo_text_type_ == TempoTextType::A_TEMPO; }

    inline void set_a_tempo() {
        before_write();
        set_tempo_text_type(TempoTextType::A_TEMPO);
    }

    inline bool is_tempo_primo() const { return tempo_text_type_ == TempoTextType::TEMPO_PRIMO; }

    inline void set_tempo_primo() {
        before_write();
        set_tempo_text_type(TempoTextType::TEMPO_PRIMO);
    }

    inline bool play_tempo_text() const { return play_tempo_text_; }

    inline void set_play_tempo_text(bool v) {
        before_write();
        play_tempo_text_ = v;
    }

    inline bool follow_text() const { return follow_text_; }

    inline void set_follow_text(bool v) {
        before_write();
        follow_text_ = v;
    }

    bool update_tempo();
    loia::Optional<engrave::Diagnostic> update_tempo_with_diagnostic();
    engrave::Result<void> set_tempo_mark(const TempoMark &mark);
    void set_plain_text_impl(PlainText text);
    loia::String readable_text() const;

    TDuration duration() const;

    inline const loia::Optional<TDuration> &authored_beat() const { return beat_duration_; }

    inline void set_authored_beat(TDuration beat) {
        before_write();
        beat_duration_ = beat;
    }

    TDuration display_beat() const;
    static bool valid_bpm(double bpm, TDuration beat);
    static int find_tempo_duration(loia::StrView text, int &len, TDuration &dur);
    static loia::String duration2tempo_text_string(const TDuration dur);

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid id) const;
    void change_property_impl(Pid id, const PropertyValue &, PropertyFlags ps);

    static constexpr double default_sym_size_ratio = 5.0 / 3.0;

protected:

    TempoTextType tempo_text_type_;
    BeatsPerSecond tempo_;     // beats per second
    bool follow_text_ = false; // parse text to determine tempo
    bool play_tempo_text_ = true;
    double relative_ = 0.0;
    bool is_relative_ = false;
    bool align_right_of_rehearsal_mark_ = true;
    loia::Optional<TDuration> beat_duration_;
};

inline TempoText *to_tempo_text(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_tempo_text());
    return static_cast<TempoText *>(e);
}

inline const TempoText *to_tempo_text(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_tempo_text());
    return static_cast<const TempoText *>(e);
}
} // namespace engrave::score

export namespace engrave::score {
///    Jump label
//
//   @P continueAt  string
//   @P jumpTo      string
// not used?
//      jumpType    enum (Jump.DC, .DC_AL_FINE, .DC_AL_CODA, .DS_AL_CODA, .DS_AL_FINE, .DS, USER) (read only)
//   @P playUntil   string

struct Jump final : TextBase {
private:
    DECLARE_CLASSOF(ElementType::JUMP)

public:

    Jump(DummyParentOr<Measure> parent);

    void set_jump_type(JumpType t);
    JumpType jump_type() const;

    inline Measure *measure() const { return to_measure(ownership_parent()); }

    inline loia::String jump_to() const { return jump_to_; }

    inline loia::String play_until() const { return play_until_; }

    inline loia::String continue_at() const { return continue_at_; }

    inline void set_jump_to(const loia::String &s) {
        before_write();
        record_repeat_write(*this);
        jump_to_ = s;
    }

    inline void set_play_until(const loia::String &s) {
        before_write();
        record_repeat_write(*this);
        play_until_ = s;
    }

    inline void set_continue_at(const loia::String &s) {
        before_write();
        record_repeat_write(*this);
        continue_at_ = s;
    }

    inline bool play_repeats() const { return play_repeats_; }

    inline void set_play_repeats(bool val) {
        before_write();
        record_repeat_write(*this);
        play_repeats_ = val;
    }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

private:
    loia::String jump_to_;
    loia::String play_until_;
    loia::String continue_at_;
    bool play_repeats_ = false;
};

inline Jump *to_jump(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_jump());
    return static_cast<Jump *>(e);
}

inline const Jump *to_jump(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_jump());
    return static_cast<const Jump *>(e);
}

struct JumpTypeTableItem {
    JumpType type;
    loia::StrView text;
    loia::StrView jump_to;
    loia::StrView play_until;
    loia::StrView continue_at;
};

extern const loia::Vec<JumpTypeTableItem> jump_type_table;
} // namespace engrave::score

export namespace engrave::score {
//
//   @P label       string
//   @P markerType  enum (Marker.CODA, .CODETTA, .FINE, .SEGNO, .TOCODA, .USER, .VARCODA, .VARSEGNO)

struct Marker final : TextBase {
private:
    DECLARE_CLASSOF(ElementType::MARKER)

public:
    Marker(DummyParentOr<EngravingItem> parent);
    Marker(DummyParentOr<EngravingItem> parent, TextStyleType);

    void set_marker_type(MarkerType t);

    inline MarkerType marker_type() const { return marker_type_; }

    inline bool is_segno() const { return marker_type_ == MarkerType::SEGNO || marker_type_ == MarkerType::VARSEGNO; }

    inline bool is_coda() const {
        return marker_type_ == MarkerType::CODA || marker_type_ == MarkerType::VARCODA || marker_type_ == MarkerType::CODETTA;
    }

    inline bool is_to_coda() const {
        return marker_type_ == MarkerType::TOCODA || marker_type_ == MarkerType::TOCODASYM || marker_type_ == MarkerType::DA_CODA ||
               marker_type_ == MarkerType::DA_DBLCODA;
    }

    inline bool is_right_marker() const { return engrave::base::contains(Marker::right_markers, marker_type_); }

    inline Measure *measure() const { return (Measure *) ownership_parent(); }

    inline loia::String label() const { return label_; }

    inline void set_label(const loia::String &s) {
        before_write();
        record_repeat_write(*this);
        label_ = s;
    }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

    inline bool center_on_symbol() const { return center_on_symbol_; }

    inline void set_center_on_symbol(bool val) {
        before_write();
        center_on_symbol_ = val;
    }

    static constexpr loia::Array<MarkerType, 5> right_markers{
        MarkerType::FINE, MarkerType::TOCODA, MarkerType::TOCODASYM, MarkerType::DA_CODA, MarkerType::DA_DBLCODA,
    };

    SymId repeat_symbol() const;

private:
    MarkerType marker_type_ = MarkerType::FINE;
    loia::String label_ = "fine"; ///< referenced from Jump() element

    bool center_on_symbol_ = true;
};

inline Marker *to_marker(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_marker());
    return static_cast<Marker *>(e);
}

inline const Marker *to_marker(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_marker());
    return static_cast<const Marker *>(e);
}

struct MarkerTypeTableItem {
    MarkerType type;
    loia::StrView text;
    loia::StrView label;
    bool right_aligned;
};

extern const loia::Vec<MarkerTypeTableItem> marker_type_table;
} // namespace engrave::score
