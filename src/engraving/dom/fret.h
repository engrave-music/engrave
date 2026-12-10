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

#include <loia/flat_set.h>
#include <loia/fn.h>
#include <loia/optional.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/vec.h>

#include "draw/types/font.h"
#include "engravingitem.h"

namespace mu::engraving {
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
