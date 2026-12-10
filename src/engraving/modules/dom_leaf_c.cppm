module;
#include <loia/macros/assert.h>

#include "engraving/macros.h"

export module engrave.engraving.dom:leaf_c;

import loia;
import muse.global;
import muse.draw;
import muse.mpe;
import engrave.engraving.types;
import :infra;
import :base;
import :mid;

// --- src/engraving/dom/barline.h ---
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
struct PlayCountText;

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
private:
    DECLARE_CLASSOF(ElementType::BAR_LINE)

public:
    ~BarLine();

    inline void clear_dom_links_for_rollback() noexcept {
        el_.clear();
        EngravingItem::clear_dom_links_for_rollback();
    }

    BarLine &operator=(const BarLine &) = delete;

    void set_ownership_parent(DummyParentOr<Segment> parent);

    PointF canvas_pos_impl() const; ///< position in canvas coordinates
    PointF page_pos_impl() const;   ///< position in page coordinates

    void scan_elements_impl(loia::FnRef<void(EngravingItem *)> func);
    void set_track_impl(track_idx_t t);
    void add_impl(EngravingItem *);
    void remove_impl(EngravingItem *);

    inline Segment *segment() const { return to_segment(ownership_parent()); }

    inline Measure *measure() const { return ownership_parent() ? to_measure(ownership_parent()->ownership_parent()) : nullptr; }

    inline void set_span_staff(const bool val) { span_staff_ = val; }

    inline void set_span_from(int val) { span_from_ = val; }

    inline void set_span_to(int val) { span_to_ = val; }

    void set_show_tips(bool val);

    inline bool span_staff() const { return span_staff_; }

    inline int span_from() const { return span_from_; }

    inline int span_to() const { return span_to_; }

    bool show_tips() const;

    inline DomHandleRange<EngravingItem> el() const noexcept { return DomHandleRange<EngravingItem>(score(), el_.as_span()); }

    inline const loia::Vec<ItemId> &el_ids() const noexcept { return el_; }

    inline void set_bar_line_type(BarLineType i) { bar_line_type_ = i; }

    inline BarLineType bar_line_type() const { return bar_line_type_; }

    inline BarLineType display_bar_line_type() const { return ldata()->bar_line_type.value_or(bar_line_type_); }

    bool is_top() const;
    bool is_bottom() const;

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid property_id) const;
    void change_property_impl(Pid id, const PropertyValue &, PropertyFlags ps);
    EngravingObject *property_delegate_impl(Pid) const;

    inline void set_play_count(int play_count) { play_count_ = play_count; }

    inline int play_count() const { return play_count_; }

    PlayCountText *play_count_text() const;

    void style_changed_impl();

    void calc_y();

    struct LayoutData : public EngravingItem::LayoutData {
        loia::Optional<BarLineType> bar_line_type;
        double y1 = 0.0;
        double y2 = 0.0;
    };

    DECLARE_LAYOUTDATA_METHODS(BarLine)

private:

    friend struct CheckpointAccess;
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
} // namespace mu::engraving

// --- src/engraving/dom/beamgrouping.h ---
/* SPDX-License-Identifier: GPL-3.0-only */

export namespace mu::engraving {
struct BeamGroupStep {
    ChordRest *pending = nullptr;
    ChordRest *discard = nullptr;
    ChordRest *first = nullptr;
    bool finish_before = false;
    bool finish_after = false;
    bool detach = false;
    bool append = false;
};

// Source-only transitions shared by rendering and authored-beam edits. END closes
// an established beam, but does not close the initial pair or a pending rest.
inline BeamGroupStep beam_group_step(ChordRest *pending, bool active, ChordRest *cr, BeamMode mode, bool grace) {
    BeamGroupStep step;
    step.pending = pending;
    const bool beamable = grace || cr->is_rest() || cr->duration_type().type() > DurationType::V_QUARTER;
    if (!beamable || mode == BeamMode::NONE) {
        step.finish_before = active;
        step.discard = pending;
        step.pending = nullptr;
        step.detach = true;
        return step;
    }
    if (active) {
        if (mode == BeamMode::BEGIN) {
            step.finish_before = true;
        } else {
            step.append = true;
            step.finish_after = mode == BeamMode::END;
            return step;
        }
    }
    if (!pending) {
        step.pending = cr;
    } else {
        const bool mid = mode == BeamMode::MID || mode == BeamMode::BEGIN16 || mode == BeamMode::BEGIN32;
        if (!mid && (mode == BeamMode::BEGIN || (!grace && (pending->segment()->segment_type() != cr->segment()->segment_type() ||
                                                            pending->end_tick() < cr->tick())))) {
            step.discard = pending;
            step.pending = cr;
        } else {
            step.first = pending;
            step.pending = nullptr;
            step.append = true;
        }
    }
    return step;
}
} // namespace mu::engraving

// --- src/engraving/dom/bend.h ---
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
struct Factory;

//---------------------------------------------------------
//   @@ Bend
//---------------------------------------------------------

/**********************************************************
 *    OBSOLETE CLASS
 *    Used to represent bends before version 4.2. Now
 *    replaced by the GuitarBend class.
 *********************************************************/

enum class BendType : unsigned char { BEND = 0, BEND_RELEASE, BEND_RELEASE_BEND, PREBEND, PREBEND_RELEASE, CUSTOM };

struct Bend final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::BEND)

public:
    inline Note *note() const { return to_note(ownership_parent()); }

    static const char *label[13];
    static loia::String pitch_label(int pitch);

    inline PitchValues &points() { return points_; }

    inline const PitchValues &points() const { return points_; }

    inline void add_point(const PitchValue &pv) { points_.push_back(pv); }

    inline void set_points(const PitchValues &p) { points_ = p; }

    inline bool play_bend() const { return play_bend_; }

    inline void set_play_bend(bool v) { play_bend_ = v; }

    inline loia::String font_face() const { return font_face_; }

    inline void set_font_face(loia::String f) { font_face_ = f; }

    inline double font_size() const { return font_size_; }

    inline void set_font_size(double s) { font_size_ = s; }

    inline FontStyle font_style() const { return font_style_; }

    inline void set_font_style(FontStyle s) { font_style_ = s; }

    inline Spatium line_width() const { return line_width_; }

    inline void set_line_width(Spatium w) { line_width_ = w; }

    muse::draw::Font font(double) const;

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
} // namespace mu::engraving

// --- src/engraving/dom/capo.h ---
/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2023 MuseScore Limited and others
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
} // namespace mu::engraving

// --- src/engraving/dom/figuredbass.h ---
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

/*---------------------------------------------------------
NOTE ON ARCHITECTURE

FiguredBass elements are stored in the annotations of a Segment (like for instance Harmony)

FiguredBass is rather simple: it contains only _ticks, telling the duration of the element,
and a list of FiguredBassItem elements which do most of the job. It also maintains a text with the
normalized (made uniform) version of the text, which is used during editing.

Normally, a FiguredBass element is assumed to be styled with an internally maintained text style
(based on the parameters of the general style "Figured Bass") FIGURED_BASS style and it is set
in this way upon creation and upon layout().
- - - -
FiguredBassItem contains the actually f.b. info; it is made of 4 parts (in this order):
1) prefix: one of [nothing, doubleflat, flat, natural, sharp, doublesharp, cross]
2) digit: one digit from 1 to 9
3) suffix: one of [nothing, doubleflat, flat, natural, sharp, doublesharp, cross, backslash, slash]
4) contLine: true if the item has a continuation line (whose length is determined by parent's _ticks)
and 5 parenthesis flags, one for each position before, between and after the four parts above:
each of them may contain one of [nothing, roundOpen, roundClosed, squaredOpen, squaredClosed].

There is a number of restrictions, implemented at the end of FiguredBassItem::parse().
Currently, no attempt is made to ensure that, if multiple parentheses are present, they are consistent
(matching open and closed parentheses is left to the user).

If an item cannot be parsed, the whole FiguredBass element is kept as entered, possibly un-styled.
If all items can be parsed, each item generates a display text from its properties,
lays it out so that it properly aligns under the chord, draws it at its proper location
and provides its FiguredBass parent with a normalized text for future editing.

FiguredBassItem has not use for formats (italics, bold, ...) and it is never edited directly;
more generally, it is never accessed directly, only via its FiguredBass parent;
so it is directly derived from EngravingItem and returns INVALID as type.

FiguredBass might require formatting (discouraged, but might be necessary for very uncommon cases)
and it is edited (via the normalized text); so it is derived from Text.
---------------------------------------------------------*/

inline constexpr int fbi_digit_none = -1;

///   One line of a figured bass indication
//
//   @P continuationLine   enum (FiguredBassItem.NONE, .SIMPLE, .EXTENDED)  whether item has continuation line or not, and of which type
//   @P digit              int                              main digit(s) (0 - 9)
//   @P displayText        string                           text displayed (depends on configured fonts) (read only)
//   @P normalizedText     string                           conventional textual representation of item properties (= text used during input) (read only)
//   @P parenthesis1       enum (FiguredBassItem.NONE, .ROUNDOPEN, .ROUNDCLOSED, .SQUAREDOPEN, .SQUAREDCLOSED)  parenthesis before the prefix
//   @P parenthesis2       enum (FiguredBassItem.NONE, .ROUNDOPEN, .ROUNDCLOSED, .SQUAREDOPEN, .SQUAREDCLOSED)  parenthesis after the prefix / before the digit
//   @P parenthesis3       enum (FiguredBassItem.NONE, .ROUNDOPEN, .ROUNDCLOSED, .SQUAREDOPEN, .SQUAREDCLOSED)  parenthesis after the digit / before the suffix
//   @P parenthesis4       enum (FiguredBassItem.NONE, .ROUNDOPEN, .ROUNDCLOSED, .SQUAREDOPEN, .SQUAREDCLOSED)  parenthesis after the suffix / before the cont. line
//   @P parenthesis5       enum (FiguredBassItem.NONE, .ROUNDOPEN, .ROUNDCLOSED, .SQUAREDOPEN, .SQUAREDCLOSED)  parenthesis after the cont. line
//   @P prefix             enum (FiguredBassItem.NONE, .DOUBLEFLAT, .FLAT, .NATURAL, .SHARP, .DOUBLESHARP, .PLUS, .BACKSLASH, .SLASH)  accidental before the digit
//   @P suffix             enum (FiguredBassItem.NONE, .DOUBLEFLAT, .FLAT, .NATURAL, .SHARP, .DOUBLESHARP, .PLUS, .BACKSLASH, .SLASH)  accidental/diacritic after the digit

struct FiguredBass;

struct FiguredBassItem final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::FIGURED_BASS_ITEM)

public:
    enum class Modifier : char { NONE = 0, DOUBLEFLAT, FLAT, NATURAL, SHARP, DOUBLESHARP, CROSS, BACKSLASH, SLASH, NUMOF };
    enum class Parenthesis : char { NONE = 0, ROUNDOPEN, ROUNDCLOSED, SQUAREDOPEN, SQUAREDCLOSED, NUMOF };
    enum class ContLine : char {
        NONE = 0,
        SIMPLE,  // cont. line stops at f.b. element end
        EXTENDED // cont. line joins with next element, if possible
    };

    enum class Style : char { MODERN = 0, HISTORIC, NUMOF };
    enum class Combination : char { SIMPLE = 0, CROSSED, BACKSLASHED, SLASHED, NUMOF };

    ~FiguredBassItem();

    FiguredBassItem &operator=(const FiguredBassItem &) = delete;

    bool starts_with_parenthesis() const;

    // specific API
    inline const FiguredBass *figured_bass() const { return (FiguredBass *) (ownership_parent()); }

    bool parse(loia::String &text);

    // getters / setters
    inline int ord() const { return ord_; }

    inline Modifier prefix() const { return prefix_; }

    inline void set_prefix(const Modifier &v) { prefix_ = v; }

    inline int digit() const { return digit_; }

    inline void set_digit(int val) { digit_ = val; }

    inline Modifier suffix() const { return suffix_; }

    inline void set_suffix(const Modifier &v) { suffix_ = v; }

    inline ContLine cont_line() const { return cont_line_; }

    inline void set_cont_line(const ContLine &v) { cont_line_ = v; }

    inline Parenthesis parenth1() const { return parenth_[0]; }

    inline Parenthesis parenth2() const { return parenth_[1]; }

    inline Parenthesis parenth3() const { return parenth_[2]; }

    inline Parenthesis parenth4() const { return parenth_[3]; }

    inline Parenthesis parenth5() const { return parenth_[4]; }

    inline void set_parenth1(Parenthesis v) { parenth_[0] = v; }

    inline void set_parenth2(Parenthesis v) { parenth_[1] = v; }

    inline void set_parenth3(Parenthesis v) { parenth_[2] = v; }

    inline void set_parenth4(Parenthesis v) { parenth_[3] = v; }

    inline void set_parenth5(Parenthesis v) { parenth_[4] = v; }

    loia::String normalized_text() const;

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

    struct LayoutData : public EngravingItem::LayoutData {
        loia::String display_text; // the constructed display text (read-only)
        double text_width = 0.0;   // the text width (in raster units)
    };
    DECLARE_LAYOUTDATA_METHODS(FiguredBassItem)

private:

    friend struct CheckpointAccess;
    friend struct CloneDispatch;
    friend struct Factory;
    friend struct FiguredBass;

    FiguredBassItem(FiguredBass *parent, int line = 0);
    FiguredBassItem(const FiguredBassItem &);

    // part parsing
    int parse_digit(loia::String &str);
    int parse_parenthesis(loia::String &str, int parenth_idx);
    int parse_prefix_suffix(loia::String &str, bool b_prefix);

    void regenerate_display_text();

    static const char norm_parenth_to_char[int(Parenthesis::NUMOF)];

    int ord_ = 0;                         // the line ordinal of this element in the FB stack
                                          // the parts making a FiguredBassItem up
    Modifier prefix_ = Modifier::NONE;    // the accidental coming before the body
    int digit_ = 0;                       // the main digit (if present)
    Modifier suffix_ = Modifier::NONE;    // the accidental coming after the body
    ContLine cont_line_ = ContLine::NONE; // whether the item has continuation line or not
    Parenthesis parenth_[5];              // each of the parenthesis: before, between and after parts
};

inline FiguredBassItem *to_figured_bass_item(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_figured_bass_item());
    return static_cast<FiguredBassItem *>(e);
}

inline const FiguredBassItem *to_figured_bass_item(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_figured_bass_item());
    return static_cast<const FiguredBassItem *>(e);
}

struct FiguredBassFont {
    loia::String family;
    loia::String display_name;
    double def_pitch = 0.0;
    double def_line_height = 0.0;
    char32_t display_accidental[int(FiguredBassItem::Modifier::NUMOF)]{};
    char32_t display_parenthesis[int(FiguredBassItem::Parenthesis::NUMOF)]{};
    char32_t display_digit[int(FiguredBassItem::Style::NUMOF)][10][int(FiguredBassItem::Combination::NUMOF)]{};

    bool read(XmlReader &);
};

///    A complete figured bass indication
//
//   @P onNote  bool  whether it is placed on a note beginning or between notes (read only)
//   @P ticks   int   duration in ticks

struct FiguredBass final : TextBase {
private:
    DECLARE_CLASSOF(ElementType::FIGURED_BASS)

public:

    static constexpr double fb_contline_height = 0.875;            // the % of font EM to raise the cont. line at
                                                                   // (0 = top of font; 1 = bottom of font)
    static constexpr Spatium fb_contline_left_padding = 0.1875_sp; // (3/16sp) the blank space at the left of a cont. line (in sp)
    static constexpr Spatium fb_contline_overlap = 0.125_sp;       // (1/8sp)  the overlap of an extended cont. line (in sp)
    static constexpr Spatium fb_contline_thickness = 0.09375_sp;   // (3/32sp) the thickness of a cont. line (in sp)

    ~FiguredBass();

    inline void clear_dom_links_for_rollback() noexcept {
        items_.clear();
        EngravingItem::clear_dom_links_for_rollback();
    }

    // a convenience static function to create/retrieve a new FiguredBass into/from its intended parent
    static FiguredBass *add_figured_bass_to_segment(Segment *seg, track_idx_t track, const Fraction &ext_ticks, bool *p_new);

    // static functions for font config files
    static bool read_config_file(const loia::String &file_name);
    static loia::Vec<loia::String> font_names();
    static bool font_data(int n_idx, loia::String *p_family, loia::String *p_display_name, double *p_size, double *p_line_height);

    FiguredBassItem *create_item(int line);

    void set_visible_impl(bool f);
    void regenerate_text();

    inline bool on_note() const { return on_note_; }

    inline void set_on_note(bool val) { on_note_ = val; }

    inline Segment *segment() const { return (Segment *) (ownership_parent()); }

    inline const Fraction &ticks() const { return ticks_; }

    inline void set_ticks(const Fraction &v) { ticks_ = v; }

    double additional_cont_line_x(double page_pos_y) const; // returns the X coord (in page coord) of cont. line at pagePosY, if any
    FiguredBass *next_figured_bass() const;                 // returns next *adjacent* f.b. item, if any

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

    inline loia::usize items_count() const { return items_.size(); }

    inline void append_item(FiguredBassItem *item) {
        LOIA_DEBUG_ASSERT(item && !item->dom_id().is_null());
        items_.push_back(EngravingObject::dom_handle(item));
    }

    inline DomHandleRange<FiguredBassItem> items() const noexcept { return DomHandleRange<FiguredBassItem>(score(), items_.as_span()); }

    inline const loia::Vec<FiguredBassItemId> &item_ids() const noexcept { return items_; }

    void clear_items();
    void add_item_to_linked(FiguredBassItem *item);

    // the array of configured fonts
    static const loia::Vec<FiguredBassFont> &fb_fonts();

    bool parentheses_mode() const; // read / write MusicXML support

    struct LayoutData : public TextBase::LayoutData {
        loia::Vec<double> line_lengths;   // lengths of duration indicator lines (in raster units)
        double printed_line_length = 0.0; // the length of lines actually printed (i.e. continuation lines)

        inline double line_length(loia::usize idx) const {
            if (idx < line_lengths.size()) {
                return line_lengths[idx];
            }
            return 0.0;
        }
    };
    DECLARE_LAYOUTDATA_METHODS(FiguredBass)

private:

    friend struct CheckpointAccess;
    friend struct CloneDispatch;
    friend struct Factory;
    friend struct PropertyDispatch;
    FiguredBass(DummyParentOr<Segment> parent);
    FiguredBass(const FiguredBass &);

    Sid get_property_style_impl(Pid) const;

    void delete_owned_items();

    loia::Vec<FiguredBassItemId> items_; // the individual lines of the F.B.

    bool on_note_ = true; // true if this element is on a staff note | false if it is between notes
    Fraction ticks_;      // the duration (used for cont. lines and for multiple F.B.
                          // under the same note)
};

inline FiguredBass *to_figured_bass(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_figured_bass());
    return static_cast<FiguredBass *>(e);
}

inline const FiguredBass *to_figured_bass(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_figured_bass());
    return static_cast<const FiguredBass *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/fingering.h ---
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

//---------------------------------------------------------
//   @@ Fingering
//---------------------------------------------------------

struct Fingering final : TextBase {
private:
    DECLARE_CLASSOF(ElementType::FINGERING)

public:
    Fingering(DummyParentOr<Note> parent, TextStyleType tid, ElementFlags ef = ElementFlag::ON_STAFF);
    Fingering(DummyParentOr<Note> parent, ElementFlags ef = ElementFlag::ON_STAFF);

    inline Note *note() const { return to_note(ownership_parent()); }

    ElementType layout_type() const;
    PlacementV calculate_placement() const;

    struct LayoutData : TextBase::LayoutData {
        loia::Optional<PlacementV> placed;
    };
    DECLARE_LAYOUTDATA_METHODS(Fingering)

    inline PlacementV placement_impl() const {
        const auto *ld = ldata();
        return is_styled(Pid::PLACEMENT) && is_layout_data_current() && ld->placed ? *ld->placed : EngravingItem::placement_impl();
    }

    PropertyValue property_default_impl(Pid id) const;

    bool is_on_cross_beam_side() const;
};

inline Fingering *to_fingering(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_fingering());
    return static_cast<Fingering *>(e);
}

inline const Fingering *to_fingering(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_fingering());
    return static_cast<const Fingering *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/hairpin.h ---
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
struct Hairpin;

enum class HairpinType : signed char { INVALID = -1, CRESC_HAIRPIN, DIM_HAIRPIN, CRESC_LINE, DIM_LINE };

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

    inline void set_hairpin_circled_tip(bool val) { hairpin_circled_tip_ = val; }

    inline int velo_change() const { return velo_change_; }

    inline void set_velo_change(int v) { velo_change_ = v; }

    inline Spatium hairpin_height() const { return hairpin_height_; }

    inline void set_hairpin_height(Spatium val) { hairpin_height_ = val; }

    inline Spatium hairpin_cont_height() const { return hairpin_cont_height_; }

    inline void set_hairpin_cont_height(Spatium val) { hairpin_cont_height_ = val; }

    inline bool single_note_dynamics() const { return single_note_dynamics_; }

    inline void set_single_note_dynamics(bool val) { single_note_dynamics_ = val; }

    inline ChangeMethod velo_change_method() const { return velo_change_method_; }

    inline void set_velo_change_method(ChangeMethod val) { velo_change_method_ = val; }

    inline bool is_crescendo() const { return hairpin_type_ == HairpinType::CRESC_HAIRPIN || hairpin_type_ == HairpinType::CRESC_LINE; }

    inline bool is_decrescendo() const { return hairpin_type_ == HairpinType::DIM_HAIRPIN || hairpin_type_ == HairpinType::DIM_LINE; }

    PropertyValue get_property_impl(Pid id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid id) const;

    inline bool is_line_type() const { return hairpin_type_ == HairpinType::CRESC_LINE || hairpin_type_ == HairpinType::DIM_LINE; }

    PointF line_pos_impl(Grip grip, System **system) const;

    void reset_impl();

    inline void set_voice_assignment(VoiceAssignment v) { voice_assignment_ = v; }

    inline VoiceAssignment voice_assignment() const { return voice_assignment_; }

    inline void set_direction(DirectionV v) { direction_ = v; }

    inline DirectionV direction() const { return direction_; }

    inline void set_center_between_staves(AutoOnOff v) { center_between_staves_ = v; }

    inline AutoOnOff center_between_staves() const { return center_between_staves_; }

    inline bool snap_to_item_before() const { return snap_to_item_before_; }

    inline void set_snap_to_item_before(bool v) { snap_to_item_before_ = v; }

    inline bool snap_to_item_after() const { return snap_to_item_after_; }

    inline void set_snap_to_item_after(bool v) { snap_to_item_after_ = v; }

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
} // namespace mu::engraving

// --- src/engraving/dom/instrchange.h ---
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
struct Clef;
struct KeySig;

struct InstrumentChange final : TextBase {
private:
    DECLARE_CLASSOF(ElementType::INSTRUMENT_CHANGE)

public:
    InstrumentChange(EngravingObject *parent);
    InstrumentChange(const Instrument &, EngravingObject *parent);
    InstrumentChange(const InstrumentChange &);
    ~InstrumentChange();

    inline Instrument *instrument() const { return instrument_; }

    inline void set_instrument(Instrument *i) { instrument_ = i; }

    inline void set_instrument(Instrument &&i) { *instrument_ = i; }

    void set_instrument(const Instrument &i);

    loia::Vec<KeySig *> key_sigs(bool all = false) const;
    loia::Vec<Clef *> clefs() const;

    inline bool init() const { return init_; }

    inline void set_init(bool init) { init_ = init; }

    inline Segment *segment() const { return to_segment(ownership_parent()); }

    PropertyValue property_default_impl(Pid) const;

    inline bool place_multiple_impl() const { return false; }

private:

    Instrument *instrument_ = nullptr; // Staff holds ownership if part of score
    bool init_ = false;                // Set if the instrument has been set by the user, as there is no other way to tell.
};

inline InstrumentChange *to_instrument_change(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_instrument_change());
    return static_cast<InstrumentChange *>(e);
}

inline const InstrumentChange *to_instrument_change(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_instrument_change());
    return static_cast<const InstrumentChange *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/instrtemplate.h ---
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
struct Part;
struct Staff;
struct StaffType;

//---------------------------------------------------------
//   InstrumentGenre
//---------------------------------------------------------

struct InstrumentGenre {
    loia::String id;
    loia::String name;

    inline InstrumentGenre() {}

    void write(XmlWriter &xml) const;
    void read(XmlReader &);
};

//---------------------------------------------------------
//   InstrumentFamily
//---------------------------------------------------------

struct InstrumentFamily {
    loia::String id;
    loia::String name;

    inline InstrumentFamily() {}

    void write(XmlWriter &xml) const;
    void read(XmlReader &);
};

//---------------------------------------------------------
//   InstrumentTemplate
//---------------------------------------------------------

struct InstrumentTemplate {
    InstrumentTemplate();
    InstrumentTemplate(const InstrumentTemplate &);
    ~InstrumentTemplate();
    InstrumentTemplate &operator=(const InstrumentTemplate &);

    loia::String id;
    loia::String sound_id;
    loia::String track_name;
    InstrumentLabel instrument_name;
    loia::String music_xml_id; ///< used in MusicXML 3.0
    loia::String description;  ///< a longer description of the instrument

    loia::usize staff_count = 0;
    int sequence_order = 0;

    Trait trait;

    int min_pitch_a = 0; // pitch range playable by an amateur
    int max_pitch_a = 0;
    int min_pitch_p = 0; // pitch range playable by professional
    int max_pitch_p = 0;

    Interval transpose; // for transposing instruments

    StaffGroup staff_group;
    const StaffType *staff_type_preset = nullptr;
    bool use_drumset = false;
    Drumset *drumset = nullptr;

    StringData string_data;

    loia::Vec<NamedEventList> midi_actions;
    loia::Vec<MidiArticulation> midi_articulations;
    loia::Vec<InstrChannel> channel;
    loia::Vec<const InstrumentGenre *> genres; //; list of genres this instrument belongs to
    const InstrumentFamily *family = nullptr;  //; family the instrument belongs to

    ClefTypeList clef_types[::mu::engraving::max_staves];
    int staff_lines[::mu::engraving::max_staves];
    BracketType bracket[::mu::engraving::max_staves]; // bracket type (NO_BRACKET)
    int bracket_span[::mu::engraving::max_staves];
    loia::Array<bool, ::mu::engraving::max_staves> barline_span{};
    bool small_staff[::mu::engraving::max_staves];

    bool extended = false; // belongs to extended instrument set if true
    bool single_note_dynamics = false;

    loia::String group_id;

    GlissandoStyle glissando_style = GlissandoStyle::CHROMATIC;

    bool is_valid() const;

    void write(XmlWriter &xml) const;
    void read(XmlReader &);
    ClefTypeList clef_type(staff_idx_t staff_idx) const;
    loia::String family_id() const;
    bool contains_genre(const loia::String &genre_id) const;

private:
    void init(const InstrumentTemplate &);
    void set_pitch_range(const loia::String &s, int &a, int &b) const;
    void link_genre(const loia::String &);
};

//---------------------------------------------------------
//   InstrumentGroup
//---------------------------------------------------------

struct InstrumentGroup {
    loia::String id;
    loia::String name;
    bool extended; // belongs to extended instruments set if true
    loia::Vec<const InstrumentTemplate *> instrument_templates;
    void read(XmlReader &);
    void clear();

    inline InstrumentGroup() { extended = false; }
};

//---------------------------------------------------------
//   InstrumentIndex
//---------------------------------------------------------

struct InstrumentIndex {
    int group_index = 0;
    int instr_index = 0;
    loia::usize template_count = 0;
    const InstrumentTemplate *instr_template = nullptr;

    InstrumentIndex(int g, int i, const InstrumentTemplate *it);
};

struct InstrumentCatalog {
    InstrumentCatalog();
    ~InstrumentCatalog();

    InstrumentCatalog(const InstrumentCatalog &) = delete;
    InstrumentCatalog &operator=(const InstrumentCatalog &) = delete;

    loia::Vec<const InstrumentGroup *> groups;
    loia::Vec<const InstrumentGenre *> genres;
    loia::Vec<const InstrumentFamily *> families;
    loia::Vec<MidiArticulation> articulations;
    loia::Vec<ScoreOrder> orders;
};

InstrumentCatalog &instrument_catalog();
extern bool load_instrument_templates(loia::StrView instr_templates_path);
extern const InstrumentTemplate *combined_template_search(const Instrument &instrument);
extern InstrumentIndex search_template_index_for_track_name(const loia::String &track_name);
extern InstrumentIndex search_template_index_for_id(const loia::String &id);
extern const InstrumentTemplate *search_template(const loia::String &name);
extern const InstrumentTemplate *search_template_for_music_xml_id(const loia::String &mxml_id);
extern const InstrumentTemplate *search_template_for_instr_name_list(const loia::Vec<loia::String> &name_list, bool use_drumset = false,
                                                                     bool case_sensitive = true);
extern const InstrumentTemplate *search_template_for_midi_program(int bank, int program, bool use_drumset = false);
extern const InstrumentGenre *search_instrument_genre(const loia::String &id);

extern void add_template_to_group(const InstrumentTemplate *templ, const loia::String &group_id);

extern ClefType default_clef(int patch);
} // namespace mu::engraving

// --- src/engraving/dom/jump.h ---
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

    inline void set_jump_to(const loia::String &s) { jump_to_ = s; }

    inline void set_play_until(const loia::String &s) { play_until_ = s; }

    inline void set_continue_at(const loia::String &s) { continue_at_ = s; }

    inline bool play_repeats() const { return play_repeats_; }

    inline void set_play_repeats(bool val) { play_repeats_ = val; }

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
} // namespace mu::engraving

// --- src/engraving/dom/lyrics.h ---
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
//   Lyrics
//---------------------------------------------------------

struct LyricsLine;

struct Lyrics final : TextBase {
private:
    DECLARE_CLASSOF(ElementType::LYRICS)

public:

    // MELISMA FIRST UNDERSCORE:
    // used as_ticks value to mark a melisma for which only the first chord has been spanned so far
    // and to give the user a visible feedback that the underscore has been actually entered;
    // it should be cleared to 0 at some point, so that it will not be carried over
    // if the melisma is not extended beyond a single chord, but no suitable place to do this
    // has been identified yet.
    static constexpr Fraction temp_melisma_ticks =
        Fraction::eps(); // THIS WAS A HORRIBLE HACK. At some point we must remove it and replace it with a proper solution. (M.S.)

    ~Lyrics();

    inline void clear_dom_links_for_rollback() noexcept {
        separator_ = {};
        EngravingItem::clear_dom_links_for_rollback();
    }

    inline Segment *segment() const { return to_segment(ownership_parent()->ownership_parent()); }

    inline Measure *measure() const { return to_measure(ownership_parent()->ownership_parent()->ownership_parent()); }

    inline ChordRest *chord_rest() const { return to_chord_rest(ownership_parent()); }

    inline void set_verse(int n) { verse_ = n; }

    inline int verse() const { return verse_; }

    inline bool is_even() const { return verse_ % 2; }

    inline void set_syllabic(LyricsSyllabic s) { syllabic_ = s; }

    inline LyricsSyllabic syllabic() const { return syllabic_; }

    void add_impl(EngravingItem *);
    void remove_impl(EngravingItem *);

    inline const Fraction &ticks() const { return ticks_; }

    inline void set_ticks(const Fraction &tick) { ticks_ = tick; }

    Fraction end_tick() const;
    void remove_from_score();

    void adjust_previous();

    inline bool need_remove_invalid_segments() const { return need_remove_invalid_segments_; }

    void set_need_remove_invalid_segments();
    void remove_invalid_segments();

    LyricsLine *separator() const;

    inline LyricsLineId separator_id() const noexcept { return separator_; }

    void set_separator(LyricsLine *s);

private:
    bool source_melisma() const;
public:
    bool is_melisma() const;

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid id) const;
    void change_property_impl(Pid id, const PropertyValue &, PropertyFlags ps);
    void reset_impl();
    void trigger_layout_impl() const;

    double y_relative_to_staff() const;
    void set_y_relative_to_staff(double y);

    inline bool avoid_barlines() const { return avoid_barlines_; }

    inline void set_avoid_barlines(bool v) { avoid_barlines_ = v; }

private:

    friend struct CheckpointAccess;
    friend struct Factory;
    friend struct CloneDispatch;
    Lyrics(DummyParentOr<ChordRest> parent);
    Lyrics(const Lyrics &);

    int verse_ = 0;  // row index
    Fraction ticks_; // if > 0 then draw an underline to tick() + _ticks (melisma)
    LyricsSyllabic syllabic_ = LyricsSyllabic::SINGLE;
    LyricsLineId separator_{};
    bool need_remove_invalid_segments_ = false;
    bool avoid_barlines_ = true;
};

inline Lyrics *to_lyrics(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_lyrics());
    return static_cast<Lyrics *>(e);
}

inline const Lyrics *to_lyrics(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_lyrics());
    return static_cast<const Lyrics *>(e);
}

//---------------------------------------------------------
//   LyricsLine
///   \cond PLUGIN_API \private \endcond
//---------------------------------------------------------

struct LyricsLineSegmentData : LineSegmentDataBase {
    loia::Vec<LineF> dashes;
};

struct LyricsLine : SLine {
private:
    DECLARE_CLASSOF(ElementType::LYRICSLINE)

public:
    struct LayoutData : public SLine::LayoutData {
        loia::Vec<LyricsLineSegmentData> segments;
        ~LayoutData() noexcept;
    };
    DECLARE_LAYOUTDATA_METHODS(LyricsLine)

    LyricsLine(DummyParentOr<EngravingItem> parent);
    LyricsLine(const LyricsLine &);

    void remove_unmanaged_impl();
    void do_compute_end_element_impl();

    Lyrics *lyrics() const;

    Lyrics *next_lyrics() const;

    inline LyricsId next_lyrics_id() const noexcept { return next_lyrics_; }

    void set_next_lyrics(Lyrics *l);

    bool is_end_melisma() const;

    inline bool is_dash() const { return !is_end_melisma(); }

    int verse() const;
    bool lyrics_place_above() const;
    bool lyrics_add_to_skyline() const;
    double line_spacing() const;
    double base_line_shift() const;

    const loia::Vec<LyricsLineSegmentData> &lyrics_segments() const;
    LyricsLineSegmentData *lyrics_segment_at(loia::usize idx);
    const LyricsLineSegmentData *lyrics_segment_at(loia::usize idx) const;

    bool set_property_impl(Pid property_id, const PropertyValue &v);
    PropertyValue property_default_impl(Pid id) const;
    Sid get_property_style_impl(Pid) const;

protected:
    LyricsLine(const ElementType &type, DummyParentOr<EngravingItem> parent, ElementFlags = ElementFlag::NOTHING);
    LyricsLine(ElementType type, const LyricsLine &);

    LyricsId next_lyrics_{};
};

inline LyricsLine *to_lyrics_line(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_lyrics_line());
    return static_cast<LyricsLine *>(e);
}

inline const LyricsLine *to_lyrics_line(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_lyrics_line());
    return static_cast<const LyricsLine *>(e);
}

struct PartialLyricsLine final : LyricsLine {
private:
    DECLARE_CLASSOF(ElementType::PARTIAL_LYRICSLINE)

public:
    PartialLyricsLine(DummyParentOr<EngravingItem> parent);
    PartialLyricsLine(const PartialLyricsLine &);

    void do_compute_end_element_impl();

    inline Lyrics *lyrics_impl() const { return nullptr; }

    inline void set_is_end_melisma(bool val) { is_end_melisma_ = val; }

    inline bool is_end_melisma_impl() const { return is_end_melisma_; }

    inline void set_verse(int val) { verse_ = val; }

    inline int verse() const { return verse_; }

    inline void set_center_between_staves(AutoOnOff v) { center_between_staves_ = v; }

    inline AutoOnOff center_between_staves() const { return center_between_staves_; }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid property_id) const;
    Sid get_property_style_impl(Pid property_id) const;
    void change_property_impl(Pid id, const PropertyValue &, PropertyFlags ps);
    void reset_impl();

    Lyrics *find_lyrics_in_previous_repeat_seg() const;
    Lyrics *find_adjacent_lyrics_or_default() const;

private:
    bool is_end_melisma_ = false;
    int verse_ = 0;
    AutoOnOff center_between_staves_ = AutoOnOff::AUTO;
};

inline PartialLyricsLine *to_partial_lyrics_line(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_partial_lyrics_line());
    return static_cast<PartialLyricsLine *>(e);
}

inline const PartialLyricsLine *to_partial_lyrics_line(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_partial_lyrics_line());
    return static_cast<const PartialLyricsLine *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/marker.h ---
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

    inline bool is_right_marker() const { return muse::contains(Marker::right_markers, marker_type_); }

    inline Measure *measure() const { return (Measure *) ownership_parent(); }

    inline loia::String label() const { return label_; }

    inline void set_label(const loia::String &s) { label_ = s; }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

    inline bool center_on_symbol() const { return center_on_symbol_; }

    inline void set_center_on_symbol(bool val) { center_on_symbol_ = val; }

    static constexpr loia::Array<MarkerType, 5> right_markers{
        MarkerType::FINE, MarkerType::TOCODA, MarkerType::TOCODASYM, MarkerType::DA_CODA, MarkerType::DA_DBLCODA,
    };

    loia::String symbol_string() const;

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
} // namespace mu::engraving

// --- src/engraving/dom/playtechannotation.h ---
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
struct PlayTechAnnotation final : StaffTextBase {
private:
    DECLARE_CLASSOF(ElementType::PLAYTECH_ANNOTATION)

public:
    PlayTechAnnotation(DummyParentOr<Segment> parent, PlayingTechniqueType technique_type = PlayingTechniqueType::NATURAL,
                       TextStyleType tid = TextStyleType::STAFF);

    PlayingTechniqueType technique_type() const;
    void set_technique_type(const PlayingTechniqueType technique_type);

    inline bool play_play_tech_annotation() const { return play_play_tech_annotation_; }

    inline void set_play_play_tech_annotation(bool play) { play_play_tech_annotation_ = play; }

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
} // namespace mu::engraving

// --- src/engraving/dom/rasgueado.h ---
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
} // namespace mu::engraving

// --- src/engraving/dom/soundflag.h ---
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
} // namespace mu::engraving

// --- src/engraving/dom/staffstate.h ---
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
enum class StaffStateType : char { INSTRUMENT, TYPE, VISIBLE, INVISIBLE };

//---------------------------------------------------------
//   @@ StaffState
//---------------------------------------------------------

struct StaffState final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::STAFF_STATE)

public:

    ~StaffState();

    void set_staff_state_type(const loia::String &);

    inline void set_staff_state_type(StaffStateType st) { staff_state_type_ = st; }

    inline StaffStateType staff_state_type() const { return staff_state_type_; }

    loia::String staff_state_type_name() const;

    inline Instrument *instrument() const { return instrument_; }

    inline void set_instrument(const Instrument *i) { *instrument_ = *i; }

    inline void set_instrument(const Instrument &&i) { *instrument_ = i; }

    inline Segment *segment() { return (Segment *) ownership_parent(); }

    struct LayoutData : public EngravingItem::LayoutData {
        double lw = 0.0;
        muse::draw::PainterPath path;
    };
    DECLARE_LAYOUTDATA_METHODS(StaffState)

private:

    friend struct CheckpointAccess;
    friend struct CloneDispatch;
    friend struct Factory;
    StaffState(DummyParentOr<EngravingItem> parent);
    StaffState(const StaffState &);

    StaffStateType staff_state_type_ = StaffStateType::INVISIBLE;

    Instrument *instrument_ = nullptr;
};

inline StaffState *to_staff_state(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_staff_state());
    return static_cast<StaffState *>(e);
}

inline const StaffState *to_staff_state(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_staff_state());
    return static_cast<const StaffState *>(e);
}
} // namespace mu::engraving

// --- src/engraving/dom/textline.h ---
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

struct TextLine final : TextLineBase {
private:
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
} // namespace mu::engraving

// --- src/engraving/dom/tremolobar.h ---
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
//   @@ TremoloBar
//
//   @P userMag    double
//   @P lineWidth  double
//   @P play       bool         play tremolo bar
//---------------------------------------------------------

enum class TremoloBarType : unsigned char { DIP = 0, DIVE, RELEASE_UP, INVERTED_DIP, RETURN, RELEASE_DOWN, CUSTOM };

struct TremoloBar final : EngravingItem {
private:
    DECLARE_CLASSOF(ElementType::TREMOLOBAR)

public:

    inline PitchValues &points() { return points_; }

    inline const PitchValues &points() const { return points_; }

    inline void set_points(const PitchValues &p) { points_ = p; }

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

    inline double user_mag() const { return user_mag_; }

    inline void set_user_mag(double m) { user_mag_ = m; }

    inline void set_line_width(Spatium v) { lw_ = v; }

    inline Spatium line_width() const { return lw_; }

    inline bool play() const { return play_; }

    inline void set_play(bool val) { play_ = val; }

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
} // namespace mu::engraving
