module;
#include <loia/macros/assert.h>

#include "engraving/macros.h"

export module engrave.engraving.dom:leaf_d;

import loia;
import muse.global;
import muse.draw;
import muse.mpe;
import engrave.engraving.types;
import :infra;
import :base;
import :mid;

// --- src/engraving/dom/box.h ---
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
struct FretDiagram;
//   virtual base class for frames "boxes"

struct Box : MeasureBase {

public:
    Box(const ElementType &type, Score *parent);
    Box(const Box &);

    void add_impl(EngravingItem *e);
    double absolute_from_spatium_impl(const Spatium &val) const;

    RectF content_rect() const;

    inline Spatium box_width() const { return box_width_; }

    inline void set_box_width(Spatium val) { box_width_ = val; }

    inline Spatium box_height() const { return box_height_; }

    inline void set_box_height(Spatium val) { box_height_ = val; }

    inline double left_margin() const { return left_margin_; }

    inline double right_margin() const { return right_margin_; }

    inline double top_margin() const { return top_margin_; }

    inline double bottom_margin() const { return bottom_margin_; }

    inline void set_left_margin(double val) { left_margin_ = val; }

    inline void set_right_margin(double val) { right_margin_ = val; }

    inline void set_top_margin(double val) { top_margin_ = val; }

    inline void set_bottom_margin(double val) { bottom_margin_ = val; }

    inline Spatium top_gap() const { return top_gap_; }

    inline void set_top_gap(Spatium val) { top_gap_ = val; }

    inline Spatium bottom_gap() const { return bottom_gap_; }

    inline void set_bottom_gap(Spatium val) { bottom_gap_ = val; }

    inline bool is_auto_size_enabled() const { return is_auto_size_enabled_; }

    inline void set_auto_size_enabled(const bool val) { is_auto_size_enabled_ = val; }

    void copy_values(Box *origin);
    bool is_title_frame() const;

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

    // TODO: add a grip for moving the entire box
    // overridden in descendants

    void manage_exclusion_from_parts_impl(bool exclude);

protected:
    Box(ElementType type, const Box &);

private:
    Spatium box_width_;  // only valid for HBox
    Spatium box_height_; // only valid for VBox
    Spatium top_gap_;    // distance from previous system (left border for hbox)
                         // initialized with Sid::systemFrameDistance
    Spatium bottom_gap_; // distance to next system (right border for hbox)
                         // initialized with Sid::frameSystemDistance
    double left_margin_ = 0.0;
    double right_margin_ = 0.0; // inner margins in metric mm
    double top_margin_ = 0.0;
    double bottom_margin_ = 0.0;
    bool is_auto_size_enabled_ = true;
};

inline Box *to_box(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_box());
    return static_cast<Box *>(e);
}

inline const Box *to_box(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_box());
    return static_cast<const Box *>(e);
}

//   horizontal frame

struct HBox final : Box {
private:
    DECLARE_CLASSOF(ElementType::HBOX)

public:
    HBox(Score *parent);

    void compute_min_width_impl();

    inline bool create_system_header() const { return create_system_header_; }

    inline void set_create_system_header(bool val) { create_system_header_ = val; }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

private:
    bool create_system_header_ = true;
};

inline HBox *to_h_box(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_h_box());
    return static_cast<HBox *>(e);
}

inline const HBox *to_h_box(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_h_box());
    return static_cast<const HBox *>(e);
}

//   vertical frame

struct VBox : Box {
private:
    DECLARE_CLASSOF(ElementType::VBOX)

public:
    VBox(Score *parent);
    VBox(const VBox &);

    void add_impl(EngravingItem *e);

    double min_height() const;
    double max_height() const;

    PropertyValue get_property_impl(Pid property_id) const;
    PropertyValue property_default_impl(Pid) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);

    inline Spatium padding_to_notation_above() const { return padding_to_notation_above_; }

    inline Spatium padding_to_notation_below() const { return padding_to_notation_below_; }

protected:
    VBox(const ElementType &type, Score *parent);
    VBox(ElementType type, const VBox &);

private:
    Spatium padding_to_notation_above_;
    Spatium padding_to_notation_below_;
};

inline VBox *to_v_box(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_v_box());
    return static_cast<VBox *>(e);
}

inline const VBox *to_v_box(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_v_box());
    return static_cast<const VBox *>(e);
}

//   frame containing fret diagrams

struct FBox : VBox {
private:
    DECLARE_CLASSOF(ElementType::FBOX)

public:
    FBox(Score *parent);
    FBox(const FBox &);

    void init();

    void add_impl(EngravingItem *);
    void add_at_idx(FretDiagram *fret_diagram, loia::usize idx);

    inline double text_scale() const { return text_scale_; }

    inline double diagram_scale() const { return diagram_scale_; }

    inline Spatium column_gap() const { return column_gap_; }

    inline Spatium row_gap() const { return row_gap_; }

    inline int chords_per_row() const { return chords_per_row_; }

    inline AlignH content_horizontal_alignment() const { return content_alignment_h_; }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &val);
    PropertyValue property_default_impl(Pid property_id) const;

    void reorder_elements(const loia::Vec<loia::String> &new_order);
    loia::Vec<loia::String> diagrams_order() const;

    inline bool needs_rebuild() const { return needs_rebuild_; }

    inline void set_needs_rebuild(bool v) { needs_rebuild_ = v; }

private:

    void update_invisible_diagrams(const loia::Vec<loia::String> &current_diagrams);
    loia::usize compute_insertion_idx(const loia::String &name_of_diagram_before_this);

    double text_scale_ = 0.0;
    double diagram_scale_ = 0.0;
    Spatium column_gap_;
    Spatium row_gap_;
    int chords_per_row_ = 0;

    bool needs_rebuild_ = false;

    AlignH content_alignment_h_ = AlignH::HCENTER;

    loia::Vec<loia::String> diagrams_order_in_score_;
};

inline FBox *to_f_box(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_f_box());
    return static_cast<FBox *>(e);
}

inline const FBox *to_f_box(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_f_box());
    return static_cast<const FBox *>(e);
}

//   Text frame.

struct Text;

struct TBox : VBox {
private:
    DECLARE_CLASSOF(ElementType::TBOX)

public:
    TBox(Score *parent);
    TBox(const TBox &);
    ~TBox();

    inline void clear_dom_links_for_rollback() noexcept {
        text_ = {};
        MeasureBase::clear_dom_links_for_rollback();
    }

    Text *text() const;

    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);

    void add_impl(EngravingItem *e);
    void remove_impl(EngravingItem *el);

    PropertyValue property_default_impl(Pid) const;

private:
    TextId text_{};
};

inline TBox *to_t_box(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_t_box());
    return static_cast<TBox *>(e);
}

inline const TBox *to_t_box(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_t_box());
    return static_cast<const TBox *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/chordbracket.h ---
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
struct ChordBracket final : Arpeggio {
private:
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
} // namespace mu::engraving

// --- src/engraving/dom/chordline.h ---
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

struct Chord;
struct Note;

//---------------------------------------------------------
//   @@ ChordLine
///    bezier line attached to top note of a chord
///    implements fall, doit, plop, bend
//---------------------------------------------------------

struct ChordLine final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::CHORDLINE)

public:

    inline Chord *chord() const { return (Chord *) (ownership_parent()); }

    void set_chord_line_type(ChordLineType);

    inline ChordLineType chord_line_type() const { return chord_line_type_; }

    inline bool is_straight() const { return straight_; }

    inline void set_straight(bool straight) { straight_ = straight; }

    inline bool is_wavy() const { return wavy_; }

    inline void set_wavy(bool wavy) { wavy_ = wavy; }

    inline void set_length_x(double length) { length_x_ = length; }

    inline double length_x() const { return length_x_; }

    inline void set_length_y(double length) { length_y_ = length; }

    inline double length_y() const { return length_y_; }

    inline void set_modified(bool m) { modified_ = m; }

    inline bool modified() const { return modified_; }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;
    void reset_property_impl(Pid);

    inline bool is_to_the_left() const { return chord_line_type_ == ChordLineType::PLOP || chord_line_type_ == ChordLineType::SCOOP; }

    inline bool is_below() const { return chord_line_type_ == ChordLineType::SCOOP || chord_line_type_ == ChordLineType::FALL; }

    inline bool play_chord_line() const { return play_chord_line_; }

    inline void set_play_chord_line(bool val) { play_chord_line_ = val; }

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
        muse::draw::PainterPath path;
    };
    DECLARE_LAYOUTDATA_METHODS(ChordLine)

private:

    friend struct CheckpointAccess;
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
} // namespace mu::engraving

// --- src/engraving/dom/fret.h ---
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
struct Harmony;
struct StringData;

// Keep this in order - not used directly for comparisons, but the dots will appear in
// this order in fret multidot mode. See fretproperties.cpp.
enum class FretDotType : signed char { NORMAL = 0, CROSS, SQUARE, TRIANGLE = 3 };

enum class FretMarkerType : signed char { NONE, CIRCLE, CROSS };

struct FretItem {
    struct Barre {
        int start_string = -1;
        int end_string = -1;

        Barre() = default;

        inline Barre(int s, int e) : start_string(s), end_string(e) {}

        inline bool exists() const { return start_string > -1; }
    };

    struct Dot {
        int fret = 0;
        FretDotType dtype = FretDotType::NORMAL;
        int fingering = 0; // NOTE:JT - possible future feature?

        Dot() = default;

        inline Dot(int f, FretDotType t = FretDotType::NORMAL, bool is_part_of_slur_barre = false)
            : fret(f), dtype(t), is_part_of_slur_barre(is_part_of_slur_barre) {}

        inline bool exists() const { return fret > 0; }

        bool is_part_of_slur_barre = false;
    };

    struct Marker {
        FretMarkerType mtype = FretMarkerType::NONE;

        Marker() = default;

        inline Marker(FretMarkerType t) : mtype(t) {}

        inline bool exists() const { return mtype != FretMarkerType::NONE; }
    };

    struct MarkerTypeNameItem {
        FretMarkerType mtype = FretMarkerType::NONE;
        const char *name = nullptr;
    };

    struct DotTypeNameItem {
        FretDotType dtype = FretDotType::NORMAL;
        const char *name = nullptr;
    };

    static const loia::Vec<FretItem::MarkerTypeNameItem> marker_type_name_map;
    static const loia::Vec<FretItem::DotTypeNameItem> dot_type_name_map;

    static char32_t marker_to_char(FretMarkerType t);
    static loia::String marker_type_to_name(FretMarkerType t);
    static FretMarkerType name_to_marker_type(loia::String n);
    static loia::String dot_type_to_name(FretDotType t);
    static FretDotType name_to_dot_type(loia::String n);
};

// The three main storage containers used by fret diagrams
typedef loia::FlatMap<int, FretItem::Barre> BarreMap;
typedef loia::FlatMap<int, FretItem::Marker> MarkerMap;
typedef loia::FlatMap<int, loia::Vec<FretItem::Dot>> DotMap;

struct DiagramInfo {
    loia::String harmony_name;
    loia::String diagram_xml;
    loia::String diagram_pattern;
};

///    Fretboard diagram
//
//   @P userMag    double
//   @P strings    int  number of strings
//   @P frets      int  number of frets
//   @P fretOffset int
//
//   Note that, while strings are zero-indexed, frets are one-indexed

struct FretDiagram final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::FRET_DIAGRAM)

public:

    ~FretDiagram();

    inline void clear_dom_links_for_rollback() noexcept {
        harmony_ = {};
        EngravingItem::clear_dom_links_for_rollback();
    }

    EngravingItem *linked_clone_impl();

    Segment *segment() const;

    loia::String pattern_from_diagram() const;
    loia::Vec<loia::String> harmonies_from_pattern(const loia::String &pattern) const;
    loia::Vec<DiagramInfo> patterns_from_harmony(const loia::String &harmony_name);

    void update_diagram(const loia::String &harmony_name);

    double main_width() const;

    inline int strings() const { return strings_; }

    inline int frets() const { return frets_; }

    void set_strings(int n);

    inline void set_frets(int n) { frets_ = n; }

    void set_dot(int string, int fret, bool add = false, FretDotType dtype = FretDotType::NORMAL);
    void add_dot_for_dot_style_barre(int string, int fret);
    void remove_dot_for_dot_style_barre(int string, int fret);
    void set_barre(int start_string, int end_string, int fret);
    void set_barre(int string, int fret, bool add = false);
    void set_marker(int string, FretMarkerType marker);
    /*void setFingering(int string, int finger);*/

    void clear();
    bool is_clear() const;

    inline int fret_offset() const { return fret_offset_; }

    inline void set_fret_offset(int val) { fret_offset_ = val; }

    inline int max_frets() const { return max_frets_; }

    inline void set_max_frets(int val) { max_frets_ = val; }

    inline bool show_nut() const { return show_nut_; }

    inline void set_show_nut(bool val) { show_nut_ = val; }

    inline double user_mag() const { return user_mag_; }

    inline void set_user_mag(double m) { user_mag_ = m; }

    inline double display_mag() const {
        const auto *ld = ldata();
        return is_layout_data_current() ? ld->diagram_scale.value_or(user_mag_) : user_mag_;
    }

    int num_pos() const;

    inline Orientation orientation() const { return orientation_; }

    loia::String harmony_plain_text() const;
    loia::String harmony_display_text() const;

    Harmony *harmony() const;

    inline HarmonyId harmony_id() const noexcept { return harmony_; }

    void set_harmony(loia::String harmony_text);

    loia::Vec<FretItem::Dot> dot(int s, int f = 0) const;
    FretItem::Marker marker(int s) const;
    FretItem::Barre barre(int fret) const;

    inline const BarreMap &barres() const { return barres_; }

    inline const DotMap &dots() const { return dots_; }

    inline const MarkerMap &markers() const { return markers_; }

    muse::draw::Font fret_num_font() const;
    muse::draw::Font fingering_font() const;

    void init(StringData *, Chord *);
    void add_impl(EngravingItem *);
    void remove_impl(EngravingItem *);

    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);

    void change_property_impl(Pid id, const PropertyValue &v, PropertyFlags ps);
    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

    void set_track_impl(track_idx_t val);

    inline bool show_fingering() const { return show_fingering_; }

    inline void set_show_fingering(bool v) { show_fingering_ = v; }

    inline const loia::Vec<int> &fingering() const { return fingering_; }

    void set_fingering(loia::Vec<int> v);

    static FretDiagram *make_from_harmony_or_fret_diagram(const EngravingItem *harmony_or_fret_diagram);
    static void clear_harmony_caches();

    bool is_in_fret_box() const;
    bool is_custom(const loia::String &harmony_name_for_compare) const;

    struct FingeringItem {
        loia::String finger_number;
        PointF pos;

        inline FingeringItem(loia::String s, PointF p) : finger_number(s), pos(p) {}
    };

    struct LayoutData : public EngravingItem::LayoutData {
        loia::Optional<double> diagram_scale;
        double string_line_width = 0.0;
        double nut_line_width = 0.0;
        double nut_y = 0.0;
        double string_dist = 0.0;
        double fret_dist = 0.0;
        double marker_size = 0.0;
        double marker_y = 0.0;
        double string_extend_top = 0.0;
        double string_extend_bottom = 0.0;
        double dot_diameter = 0.0;
        double fret_num_padding = 0.0;
        double grid_height = 0.0;
        loia::Vec<FingeringItem> fingering_items;
        loia::Vec<PainterPath> slur_paths;
        loia::String fret_text = loia::String();
    };
    DECLARE_LAYOUTDATA_METHODS(FretDiagram)

private:
    friend struct CheckpointAccess;
    friend struct CloneDispatch;
    friend struct Factory;

    FretDiagram(DummyParentOr<Segment> parent);
    FretDiagram(const FretDiagram &);

    void read_harmony_to_diagram_file(loia::StrView file_path) const;

    void init_default_values();

    void remove_dot(int s, int f = 0);
    void remove_barre(int f);
    void remove_barres(int string, int fret = 0);
    void remove_marker(int s);
    void remove_dots_markers(int ss, int es, int fret);

    int strings_ = 0;
    int frets_ = 0;
    int fret_offset_ = 0;
    int max_frets_ = 0;
    bool show_nut_ = false;
    Orientation orientation_ = Orientation::VERTICAL;

    // Barres are stored in the format: K: fret, V: barre struct
    BarreMap barres_;

    // Dots stored as K: string, V: dot struct
    DotMap dots_;

    // Markers stored as K: string, V: marker struct
    MarkerMap markers_;

    HarmonyId harmony_{};

    double user_mag_ = 1.0; // allowed 0.1 - 10.0

    bool show_fingering_ = false;
    loia::Vec<int> fingering_ = loia::Vec<int>::filled(strings_, 0);
};

inline FretDiagram *to_fret_diagram(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_fret_diagram());
    return static_cast<FretDiagram *>(e);
}

inline const FretDiagram *to_fret_diagram(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_fret_diagram());
    return static_cast<const FretDiagram *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/glissando.h ---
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

struct Glissando final : SLine {
private:
    DECLARE_CLASSOF(ElementType::GLISSANDO)

    M_PROPERTY(loia::String, text, set_text)
    M_PROPERTY(GlissandoType, glissando_type, set_glissando_type)
    M_PROPERTY(GlissandoStyle, glissando_style, set_glissando_style)
    M_PROPERTY(bool, glissando_shift, set_glissando_shift)
    M_PROPERTY(loia::String, font_face, set_font_face)
    M_PROPERTY(double, font_size, set_font_size)
    M_PROPERTY(bool, show_text, set_show_text)
    M_PROPERTY(FontStyle, font_style, set_font_style)
    M_PROPERTY(int, ease_in, set_ease_in)
    M_PROPERTY(int, ease_out, set_ease_out)

public:
    struct LayoutData : public SLine::LayoutData {
        loia::Vec<LineSegmentDataBase> segments;
        ~LayoutData() noexcept;
    };
    DECLARE_LAYOUTDATA_METHODS(Glissando)

    static constexpr double gliss_palette_width = 4.0;
    static constexpr double gliss_palette_height = 4.0;

    Glissando(DummyParentOr<EngravingItem> parent);
    Glissando(const Glissando &);

    static Note *guess_initial_note(Chord *chord);

    inline loia::Optional<bool> is_harp_gliss() const { return is_harp_gliss_; }

    inline void set_is_harp_gliss(loia::Optional<bool> v) { is_harp_gliss_ = v; }

    const loia::Vec<LineSegmentDataBase> &glissando_segments() const;
    LineSegmentDataBase *glissando_segment_at(loia::usize idx);
    const LineSegmentDataBase *glissando_segment_at(loia::usize idx) const;

    // property/style methods
    Sid get_property_style_impl(Pid id) const;
    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

    static bool pitch_steps(const Spanner *spanner, loia::Vec<int> &pitch_offsets);

private:

    loia::Optional<bool> is_harp_gliss_ = loia::nullopt;
};

inline Glissando *to_glissando(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_glissando());
    return static_cast<Glissando *>(e);
}

inline const Glissando *to_glissando(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_glissando());
    return static_cast<const Glissando *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/harppedaldiagram.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2022 MuseScore Limited and others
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

using namespace mu;

export namespace mu::engraving {
enum class PedalPosition : unsigned char {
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
private:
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

    inline loia::Array<PedalPosition, ::mu::engraving::harp_string_no> get_pedal_state() const { return pedal_state_; }

    void set_pedal_state(loia::Array<PedalPosition, ::mu::engraving::harp_string_no> state);

    void set_pedal(HarpStringType harp_string, PedalPosition pedal);

    void set_playable_tpcs();

    loia::String create_diagram_text();
    void update_diagram_text();

    bool is_tpc_playable(int tpc);

    inline const loia::FlatSet<int> &playable_tpcs() const { return playable_tpcs_; }

private:

    loia::Array<PedalPosition, ::mu::engraving::harp_string_no> pedal_state_;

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
} // namespace mu::engraving

// --- src/engraving/dom/image.h ---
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
struct ImageStoreItem;

enum class ImageType : char { NONE, RASTER, SVG };

//---------------------------------------------------------
//   @@ Image
//---------------------------------------------------------

struct Image final : BSymbol {
private:
    DECLARE_CLASSOF(ElementType::IMAGE)

public:
    Image(DummyParentOr<EngravingItem> parent);
    Image(const Image &);
    ~Image();

    inline void clear_dom_links_for_rollback() noexcept {
        store_item_ = nullptr;
        BSymbol::clear_dom_links_for_rollback();
    }

    inline void detach_store_item_for_rollback() { set_store_item(nullptr); }

    inline void rebind_store_item_after_restore() {
        ImageStoreItem *saved = store_item_;
        store_item_ = nullptr;
        if (saved) {
            set_store_item(saved);
        }
    }

    bool load_from_store(loia::StrView store_path);
    bool load_from_file(loia::StrView path);
    bool load_from_data(loia::StrView suffix, loia::Span<const loia::u8>);

    void init();

    bool is_image_framed() const;
    double image_aspect_ratio() const;

    inline void set_size(const SizeF &s) { size_ = s; }

    inline SizeF size() const { return size_.is_null() ? pixel2size(image_size()) : size_; }

    SizeF source_size(double spatium) const;

    void update_image_height(const double &height);
    void update_image_width(const double &width);
    double image_height() const;
    double image_width() const;

    inline bool lock_aspect_ratio() const { return lock_aspect_ratio_; }

    inline void set_lock_aspect_ratio(bool v) { lock_aspect_ratio_ = v; }

    inline bool auto_scale() const { return auto_scale_; }

    inline void set_auto_scale(bool v) { auto_scale_ = v; }

    inline ImageStoreItem *store_item() const { return store_item_; }

    inline bool size_is_spatium() const { return size_is_spatium_; }

    inline void set_size_is_spatium(bool val) { size_is_spatium_ = val; }

    inline const loia::String &store_path() const { return store_path_; }

    inline void set_store_path(loia::StrView p) { store_path_ = p; }

    PropertyValue get_property_impl(Pid) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid id) const;

    SizeF image_size() const;

    void set_image_type(ImageType);

    inline ImageType image_type() const { return image_type_; }

    inline bool is_valid() const { return raster_doc_.has_value() || (image_type_ == ImageType::SVG && store_item_ != nullptr); }

    inline const muse::draw::Pixmap *raster_image() const { return raster_doc_ ? raster_doc_->get() : nullptr; }

    SizeF pixel2size(const SizeF &s) const;
    SizeF size2pixel(const SizeF &s) const;

    inline const muse::draw::Pixmap &buffer() const { return buffer_; }

    inline void set_buffer(const muse::draw::Pixmap &p) const { buffer_ = p; }

    inline bool dirty() const { return dirty_; }

    inline void set_dirty(bool val) const { dirty_ = val; }

private:
    void set_store_item(ImageStoreItem *item);

    ImageStoreItem *store_item_ = nullptr;
    loia::String store_path_;           // the path of the img in the ImageStore
    mutable muse::draw::Pixmap buffer_; // cached rendering
    SizeF size_;                        // in absolute or spatium units
    bool lock_aspect_ratio_ = false;
    bool auto_scale_ = false; // fill parent frame
    bool size_is_spatium_ = false;
    mutable bool dirty_ = false;

    loia::Optional<loia::Box<muse::draw::Pixmap>> raster_doc_;

    ImageType image_type_ = ImageType::NONE;
};

inline Image *to_image(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_image());
    return static_cast<Image *>(e);
}

inline const Image *to_image(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_image());
    return static_cast<const Image *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/keysig.h ---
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
struct Segment;

struct KeySig final : EngravingItem {
private:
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

    inline void set_key_sig_event(const KeySigEvent &e) { sig_ = e; }

    inline bool show_courtesy() const { return show_courtesy_; }

    inline void set_show_courtesy(bool v) { show_courtesy_ = v; }

    inline KeyMode mode() const { return sig_.mode(); }

    inline void set_mode(KeyMode v) { sig_.set_mode(v); }

    inline JianpuNumbering jianpu_numbering() const { return sig_.jianpu_numbering(); }

    inline void set_jianpu_numbering(JianpuNumbering v) { sig_.set_jianpu_numbering(v); }

    inline Key jianpu_tonic_key() const { return sig_.jianpu_tonic_key(); }

    inline void set_jianpu_tonic_key(Key v) { sig_.set_jianpu_tonic_key(v); }

    inline KeyMode jianpu_tonic_mode() const { return sig_.jianpu_tonic_mode(); }

    inline void set_jianpu_tonic_mode(KeyMode v) { sig_.set_jianpu_tonic_mode(v); }

    PointF staff_offset_impl() const;

    inline bool hide_naturals() const { return hide_naturals_; }

    inline void set_hide_naturals(bool hide) { hide_naturals_ = hide; }

    inline void set_for_instrument_change(bool for_instrument_change) { sig_.set_for_instrument_change(for_instrument_change); }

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
    friend struct CheckpointAccess;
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
} // namespace mu::engraving

// --- src/engraving/dom/mmrestrange.h ---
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
enum class MMRestRangeBracketType : unsigned char { BRACKETS, PARENTHESES, NONE };

struct MMRestRange : MeasureNumberBase {
private:
    DECLARE_CLASSOF(ElementType::MMREST_RANGE)

    /// Bracketing: [18-24], (18-24) or 18-24
    M_PROPERTY(MMRestRangeBracketType, bracket_type, set_bracket_type)

public:
    MMRestRange(DummyParentOr<Measure> parent);
    MMRestRange(const MMRestRange &other);

    PropertyValue get_property_impl(Pid id) const;
    bool set_property_impl(Pid id, const PropertyValue &val);

    void set_xml_text_impl(const loia::String &);
};

inline MMRestRange *to_mm_rest_range(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_mm_rest_range());
    return static_cast<MMRestRange *>(e);
}

inline const MMRestRange *to_mm_rest_range(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_mm_rest_range());
    return static_cast<const MMRestRange *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/pedal.h ---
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
} // namespace mu::engraving

// --- src/engraving/dom/pickscrape.h ---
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
} // namespace mu::engraving

// --- src/engraving/dom/sharedpart.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited and others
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
loia::String dump(const SharedTrackMap &map);

struct AuthoredStaveSharingState {
    SharedTrackMap user_track_map;
    bool is_reset = false;
    bool operator==(const AuthoredStaveSharingState &) const noexcept = default;
};

using AuthoredStaveSharingStates = loia::Vec<loia::Pair<Fraction, AuthoredStaveSharingState>>;

struct SharedPart final : Part {
private:
    DECLARE_CLASSOF(ElementType::SHARED_PART)

public:
    SharedPart(Score *score);

    inline SharedPart(CheckpointCopyTag, const SharedPart &other)
        : Part(CheckpointCopyTag{}, other), is_same_instruments_(other.is_same_instruments_), authored_states_(other.authored_states_),
          enabled_(other.enabled_), origin_parts_(other.origin_parts_) {}

    inline void clear_dom_links_for_rollback() noexcept {
        origin_parts_.clear();
        Part::clear_dom_links_for_rollback();
    }

    void add_origin_part(Part *p, loia::usize position = muse::nidx);
    void remove_origin_part(Part *p);

    loia::Vec<Part *> origin_parts() const;

    inline const loia::Vec<PartId> &origin_part_ids() const noexcept { return origin_parts_; }

    const Part *origin_part_impl(track_idx_t shared_track, const Fraction &tick) const;
    Part *origin_part_for_staff(staff_idx_t shared_staff_idx, const Fraction &tick) const;

    loia::String part_name_impl() const;

    PropertyValue get_property_impl(Pid pid) const;
    PropertyValue property_default_impl(Pid pid) const;
    bool set_property_impl(Pid pid, const PropertyValue &v);

    bool enabled() const;
    bool show_impl() const;

    const SharedTrackMap &track_map_at_tick(const Fraction &tick) const;
    const RenderedStaveSharingState *rendered_state_at_tick(const Fraction &tick) const;
    const RenderedStaveSharingStates &rendered_states() const;
    void set_rendered_state(const Fraction &tick, RenderedStaveSharingState state);
    void remove_rendered_states(const Fraction &start_tick, const Fraction &end_tick);

    inline const AuthoredStaveSharingStates &authored_states() const { return authored_states_; }

    const AuthoredStaveSharingState *exact_authored_state(const Fraction &tick) const;
    void set_authored_state(const Fraction &tick, AuthoredStaveSharingState state);
    void remove_authored_state(const Fraction &tick);
    void insert_time_shared(const Fraction &tick, const Fraction &len);

    bool is_same_instruments_at_tick(const Fraction &tick);

    inline bool is_same_instruments() const { return is_same_instruments_; }

private:
    Part *mapped_origin_part(track_idx_t shared_track, const Fraction &tick) const;

    void compute_is_same_instruments();
    bool is_same_instruments_ = true;

    AuthoredStaveSharingStates authored_states_;
    bool enabled_ = true;
    loia::Vec<PartId> origin_parts_;
};

inline SharedPart *to_shared_part(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_shared_part());
    return static_cast<SharedPart *>(e);
}

inline const SharedPart *to_shared_part(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_shared_part());
    return static_cast<const SharedPart *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/stafftypechange.h ---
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
struct StaffType;

//---------------------------------------------------------
//   @@ StaffTypeChange
//---------------------------------------------------------

struct StaffTypeChange final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::STAFFTYPE_CHANGE)

public:
    ~StaffTypeChange();

    inline void clear_dom_links_for_rollback() noexcept {
        if (!owns_staff_type_) {
            staff_type_ = nullptr;
        }
        EngravingItem::clear_dom_links_for_rollback();
    }

    inline bool owns_staff_type() const noexcept { return owns_staff_type_; }

    inline const StaffType *staff_type() const { return staff_type_; }

    void set_staff_type(StaffType *st, bool owned);

    inline double lw() const { return lw_; }

    inline Measure *measure() const { return to_measure(ownership_parent()); }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

private:

    friend struct CheckpointAccess;
    friend struct CloneDispatch;
    friend struct MutationDispatch;
    friend struct Factory;
    StaffTypeChange(DummyParentOr<MeasureBase> parent);
    StaffTypeChange(const StaffTypeChange &);

    void spatium_changed_impl(double old_value, double new_value);

    StaffType *staff_type_ = nullptr;
    bool owns_staff_type_ = false;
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
} // namespace mu::engraving

// --- src/engraving/dom/stavesharinglabel.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited and others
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
} // namespace mu::engraving

// --- src/engraving/dom/sticking.h ---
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
} // namespace mu::engraving

// --- src/engraving/dom/stringtunings.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2022 MuseScore Limited and others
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
struct StringTunings final : StaffTextBase {
private:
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

    void update_text();

    bool no_string_visible() const;

    void trigger_layout_impl() const;

private:
    loia::String generate_text() const;

    loia::String preset_;
    loia::Vec<string_idx_t> visible_strings_;
    StringData string_data_;

    bool no_string_visible_ = false;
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
} // namespace mu::engraving

// --- src/engraving/dom/tempotext.h ---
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
enum class TempoTextType : signed char {
    NORMAL,
    A_TEMPO,
    TEMPO_PRIMO,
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
        is_relative_ = true;
        relative_ = v;
    }

    inline double relative_value() const { return relative_; }

    inline bool is_normal() const { return tempo_text_type_ == TempoTextType::NORMAL; }

    inline void set_normal() { set_tempo_text_type(TempoTextType::NORMAL); }

    inline bool is_a_tempo() const { return tempo_text_type_ == TempoTextType::A_TEMPO; }

    inline void set_a_tempo() { set_tempo_text_type(TempoTextType::A_TEMPO); }

    inline bool is_tempo_primo() const { return tempo_text_type_ == TempoTextType::TEMPO_PRIMO; }

    inline void set_tempo_primo() { set_tempo_text_type(TempoTextType::TEMPO_PRIMO); }

    inline bool play_tempo_text() const { return play_tempo_text_; }

    inline void set_play_tempo_text(bool v) { play_tempo_text_ = v; }

    inline bool follow_text() const { return follow_text_; }

    inline void set_follow_text(bool v) { follow_text_ = v; }

    void update_tempo();

    TDuration duration() const;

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
};

inline TempoText *to_tempo_text(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_tempo_text());
    return static_cast<TempoText *>(e);
}

inline const TempoText *to_tempo_text(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_tempo_text());
    return static_cast<const TempoText *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/tripletfeel.h ---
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
enum class TripletFeelType : unsigned char { NONE, TRIPLET_8TH, TRIPLET_16TH, DOTTED_8TH, DOTTED_16TH, SCOTTISH_8TH, SCOTTISH_16TH };

//---------------------------------------------------------
//   TripletFeel
//---------------------------------------------------------

struct TripletFeel final : SystemText {
private:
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
} // namespace mu::engraving

// --- src/engraving/dom/volta.h ---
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

struct Volta;
struct Measure;

struct Volta final : TextLineBase {
private:
    DECLARE_CLASSOF(ElementType::VOLTA)

public:
    enum class Type : char { OPEN, CLOSED };

    Volta(DummyParentOr<EngravingItem> parent);

    void set_channel() const;

    inline loia::Vec<int> endings() const { return endings_; }

    inline loia::Vec<int> &endings() { return endings_; }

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
} // namespace mu::engraving
