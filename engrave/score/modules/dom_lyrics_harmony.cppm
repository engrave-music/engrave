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

export module engrave.score.dom:lyrics_harmony;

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

export namespace engrave::score {
//---------------------------------------------------------
//   Lyrics
//---------------------------------------------------------

struct Lyrics final : TextBase {
    friend struct TxTraits<Lyrics>;
private:
    Lyrics(Lyrics &&) noexcept = default;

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

    inline void clear_dom_links_for_tx() noexcept {
        separator_ = {};
        EngravingItem::clear_dom_links_for_tx();
    }

    inline Segment *segment() const { return to_segment(ownership_parent()->ownership_parent()); }

    inline Measure *measure() const { return to_measure(ownership_parent()->ownership_parent()->ownership_parent()); }

    inline ChordRest *chord_rest() const { return to_chord_rest(ownership_parent()); }

    void apply_verse(int verse);
    void apply_melisma_ticks(Fraction ticks);

    inline void set_verse(int n) {
        before_write();
        verse_ = n;
    }

    inline int verse() const { return verse_; }

    inline bool is_even() const { return verse_ % 2; }

    inline void set_syllabic(LyricsSyllabic s) {
        before_write();
        syllabic_ = s;
    }

    inline LyricsSyllabic syllabic() const { return syllabic_; }

    void add_impl(EngravingItem *);
    void remove_impl(EngravingItem *);

    inline const Fraction &ticks() const { return ticks_; }

    inline void set_ticks(const Fraction &tick) {
        before_write();
        ticks_ = tick;
    }

    Fraction end_tick() const;
    void remove_from_score();

    void adjust_previous();

    inline bool need_remove_invalid_segments() const { return need_remove_invalid_segments_; }

    void set_need_remove_invalid_segments();
    void remove_invalid_segments();

    struct LayoutData : TextBase::LayoutData {
        LyricsLine *separator = nullptr;
    };
    DECLARE_LAYOUTDATA_METHODS(Lyrics)

    inline LyricsLine *rendered_separator() const { return ldata()->separator; }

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
    void trigger_layout_impl();

    double y_relative_to_staff() const;
    void set_y_relative_to_staff(double y);
    void set_y_relative_to_staff(double y, rendering::score::LayoutDataStore &store) const;

    inline bool avoid_barlines() const { return avoid_barlines_; }

    inline void set_avoid_barlines(bool v) {
        before_write();
        avoid_barlines_ = v;
    }

private:

    friend struct TxAccess;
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
    friend struct TxTraits<LyricsLine>;
protected:
    LyricsLine(LyricsLine &&) noexcept = default;

private:
    DECLARE_CLASSOF(ElementType::LYRICSLINE)

public:
    struct LayoutData : public SLine::LayoutData {
        loia::Vec<LyricsLineSegmentData> segments;
        ~LayoutData() noexcept;
    };
    DECLARE_LAYOUTDATA_METHODS(LyricsLine)

    LyricsLine(DummyParentOr<EngravingItem> parent);
    LyricsLine(const EngravingItem *parent);
    LyricsLine(const LyricsLine &);

    void remove_unmanaged_impl();
    void do_compute_end_element_impl();

    Lyrics *lyrics() const;

    Lyrics *next_lyrics() const;

    inline LyricsId next_lyrics_id() const noexcept { return next_lyrics_; }

    void set_next_lyrics(Lyrics *l);

    void apply_lyrics_span(Fraction length);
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
    friend struct TxTraits<PartialLyricsLine>;
private:
    PartialLyricsLine(PartialLyricsLine &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::PARTIAL_LYRICSLINE)

public:
    PartialLyricsLine(DummyParentOr<EngravingItem> parent);
    PartialLyricsLine(const PartialLyricsLine &);

    void do_compute_end_element_impl();

    inline Lyrics *lyrics_impl() const { return nullptr; }

    inline void set_is_end_melisma(bool val) {
        before_write();
        is_end_melisma_ = val;
    }

    inline bool is_end_melisma_impl() const { return is_end_melisma_; }

    inline void set_verse(int val) {
        before_write();
        verse_ = val;
    }

    inline int verse() const { return verse_; }

    inline void set_center_between_staves(AutoOnOff v) {
        before_write();
        center_between_staves_ = v;
    }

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
} // namespace engrave::score

export namespace engrave::score {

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
} // namespace engrave::score

export namespace engrave::score {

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

struct FiguredBassItem final : EngravingItem {
    friend struct TxTraits<FiguredBassItem>;
private:
    FiguredBassItem(FiguredBassItem &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::FIGURED_BASS_ITEM)

public:
    enum struct Modifier : char { NONE = 0, DOUBLEFLAT, FLAT, NATURAL, SHARP, DOUBLESHARP, CROSS, BACKSLASH, SLASH, NUMOF };
    enum struct Parenthesis : char { NONE = 0, ROUNDOPEN, ROUNDCLOSED, SQUAREDOPEN, SQUAREDCLOSED, NUMOF };
    enum struct ContLine : char {
        NONE = 0,
        SIMPLE,  // cont. line stops at f.b. element end
        EXTENDED // cont. line joins with next element, if possible
    };

    enum struct Style : char { MODERN = 0, HISTORIC, NUMOF };
    enum struct Combination : char { SIMPLE = 0, CROSSED, BACKSLASHED, SLASHED, NUMOF };

    ~FiguredBassItem();

    FiguredBassItem &operator=(const FiguredBassItem &) = delete;

    bool starts_with_parenthesis() const;

    // specific API
    inline const FiguredBass *figured_bass() const { return (FiguredBass *) (ownership_parent()); }

    bool parse(loia::String &text);

    // getters / setters
    inline int ord() const { return ord_; }

    inline Modifier prefix() const { return prefix_; }

    inline void set_prefix(const Modifier &v) {
        before_write();
        prefix_ = v;
    }

    inline int digit() const { return digit_; }

    inline void set_digit(int val) {
        before_write();
        digit_ = val;
    }

    inline Modifier suffix() const { return suffix_; }

    inline void set_suffix(const Modifier &v) {
        before_write();
        suffix_ = v;
    }

    inline ContLine cont_line() const { return cont_line_; }

    inline void set_cont_line(const ContLine &v) {
        before_write();
        cont_line_ = v;
    }

    inline Parenthesis parenth1() const { return parenth_[0]; }

    inline Parenthesis parenth2() const { return parenth_[1]; }

    inline Parenthesis parenth3() const { return parenth_[2]; }

    inline Parenthesis parenth4() const { return parenth_[3]; }

    inline Parenthesis parenth5() const { return parenth_[4]; }

    inline void set_parenth1(Parenthesis v) {
        before_write();
        parenth_[0] = v;
    }

    inline void set_parenth2(Parenthesis v) {
        before_write();
        parenth_[1] = v;
    }

    inline void set_parenth3(Parenthesis v) {
        before_write();
        parenth_[2] = v;
    }

    inline void set_parenth4(Parenthesis v) {
        before_write();
        parenth_[3] = v;
    }

    inline void set_parenth5(Parenthesis v) {
        before_write();
        parenth_[4] = v;
    }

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

    friend struct TxAccess;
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
    friend struct TxTraits<FiguredBass>;
private:
    FiguredBass(FiguredBass &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::FIGURED_BASS)

public:

    static constexpr double fb_contline_height = 0.875;            // the % of font EM to raise the cont. line at
                                                                   // (0 = top of font; 1 = bottom of font)
    static constexpr Spatium fb_contline_left_padding = 0.1875_sp; // (3/16sp) the blank space at the left of a cont. line (in sp)
    static constexpr Spatium fb_contline_overlap = 0.125_sp;       // (1/8sp)  the overlap of an extended cont. line (in sp)
    static constexpr Spatium fb_contline_thickness = 0.09375_sp;   // (3/32sp) the thickness of a cont. line (in sp)

    ~FiguredBass();

    inline void clear_dom_links_for_tx() noexcept {
        items_.clear();
        EngravingItem::clear_dom_links_for_tx();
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

    inline void set_on_note(bool val) {
        before_write();
        on_note_ = val;
    }

    inline Segment *segment() const { return (Segment *) (ownership_parent()); }

    inline const Fraction &ticks() const { return ticks_; }

    inline void set_ticks(const Fraction &v) {
        before_write();
        ticks_ = v;
    }

    double additional_cont_line_x(double page_pos_y) const; // returns the X coord (in page coord) of cont. line at pagePosY, if any
    FiguredBass *next_figured_bass() const;                 // returns next *adjacent* f.b. item, if any

    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

    inline loia::usize items_count() const { return items_.size(); }

    inline void append_item(FiguredBassItem *item) {
        before_write();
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

    friend struct TxAccess;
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
} // namespace engrave::score

export namespace engrave::score {

// Keep this in order - not used directly for comparisons, but the dots will appear in
// this order in fret multidot mode. See fretproperties.cpp.
enum struct FretDotType : signed char { NORMAL = 0, CROSS, SQUARE, TRIANGLE = 3 };

enum struct FretMarkerType : signed char { NONE, CIRCLE, CROSS };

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

        inline Dot(int f, FretDotType t = FretDotType::NORMAL) : fret(f), dtype(t) {}

        inline bool exists() const { return fret > 0; }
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
using BarreMap = loia::FlatMap<int, FretItem::Barre>;
using MarkerMap = loia::FlatMap<int, FretItem::Marker>;
using DotMap = loia::FlatMap<int, loia::Vec<FretItem::Dot>>;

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
    friend struct TxTraits<FretDiagram>;
private:
    FretDiagram(FretDiagram &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::FRET_DIAGRAM)

public:

    ~FretDiagram();

    inline void clear_dom_links_for_tx() noexcept {
        harmony_ = {};
        EngravingItem::clear_dom_links_for_tx();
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

    inline void set_frets(int n) {
        before_write();
        frets_ = n;
    }

    void set_dot(int string, int fret, bool add = false, FretDotType dtype = FretDotType::NORMAL);

    void set_barre(int start_string, int end_string, int fret);
    void set_barre(int string, int fret, bool add = false);
    void set_marker(int string, FretMarkerType marker);
    /*void setFingering(int string, int finger);*/

    void clear();
    bool is_clear() const;

    inline int fret_offset() const { return fret_offset_; }

    inline void set_fret_offset(int val) {
        before_write();
        fret_offset_ = val;
    }

    inline int max_frets() const { return max_frets_; }

    inline void set_max_frets(int val) {
        before_write();
        max_frets_ = val;
    }

    inline bool show_nut() const { return show_nut_; }

    inline void set_show_nut(bool val) {
        before_write();
        show_nut_ = val;
    }

    inline double user_mag() const { return user_mag_; }

    inline void set_user_mag(double m) {
        before_write();
        user_mag_ = m;
    }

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

    engrave::base::draw::Font fret_num_font() const;
    engrave::base::draw::Font fingering_font() const;

    void init(StringData *, Chord *);
    void add_impl(EngravingItem *);
    void remove_impl(EngravingItem *);

    void scan_elements_impl(loia::FnRef<void(const EngravingItem *)> func) const;

    void change_property_impl(Pid id, const PropertyValue &v, PropertyFlags ps);
    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &);
    PropertyValue property_default_impl(Pid) const;

    void set_track_impl(track_idx_t val);

    inline bool show_fingering() const { return show_fingering_; }

    inline void set_show_fingering(bool v) {
        before_write();
        show_fingering_ = v;
    }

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
        DotMap display_dots;
        loia::Vec<PainterPath> slur_paths;
        loia::String fret_text = loia::String();
    };
    DECLARE_LAYOUTDATA_METHODS(FretDiagram)

private:
    friend struct TxAccess;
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
} // namespace engrave::score

export namespace engrave::score {

enum struct HarmonyType : unsigned char { STANDARD, ROMAN, NASHVILLE };

enum struct HarmonyRenderItemType : unsigned char { TEXT, PAREN };

struct HarmonyRenderItemCommon {
    HarmonyRenderItemCommon() noexcept = default;

    inline HarmonyRenderItemCommon(bool align, double input_x, double input_y) noexcept : h_align_(align), pos_(input_x, input_y) {}

    inline PointF pos() const noexcept { return pos_ + offset_; }

    inline double x() const noexcept { return pos_.x(); }

    inline double y() const noexcept { return pos_.y(); }

    inline void movex(double v) noexcept { pos_.rx() += v; }

    inline void movey(double v) noexcept { pos_.ry() += v; }

    inline void setx(double v) noexcept { pos_.rx() = v; }

    inline void sety(double v) noexcept { pos_.ry() = v; }

    inline void set_offset(const PointF &p) noexcept { offset_ = p; }

    inline bool align() const noexcept { return h_align_; }

private:
    bool h_align_ = true;
    PointF offset_; // Offset for placing within the TextBase.
    PointF pos_;    // Position of segments relative to Harmony position
};

struct ChordSymbolParen : HarmonyRenderItemCommon {
    inline ChordSymbolParen(DirectionH dir, bool h_align, double input_x, double input_y) noexcept
        : HarmonyRenderItemCommon(h_align, input_x, input_y) {
        paren.direction = dir;
        paren.generated = true;
    }

    ChordSymbolParen(const ChordSymbolParen &) = default;
    ChordSymbolParen &operator=(const ChordSymbolParen &) = default;
    ChordSymbolParen(ChordSymbolParen &&) noexcept = default;
    ChordSymbolParen &operator=(ChordSymbolParen &&) noexcept = default;
    ~ChordSymbolParen() noexcept = default;

    inline RectF bounding_rect() const { return paren.bbox(); }

    inline RectF tight_bounding_rect() const { return paren.bbox(); }

    double top = loia::max_value<double>();
    double bottom = -loia::max_value<double>();
    double closing_paren_pos = -loia::max_value<double>();

    ParenthesisData paren;

    inline double height() const { return paren.bbox().height(); }

    inline double left_padding() const noexcept { return paren.direction == DirectionH::LEFT ? outer_padding : inner_padding; }

    inline double right_padding() const noexcept { return paren.direction == DirectionH::LEFT ? inner_padding : outer_padding; }

    inline HarmonyRenderItemType type() const noexcept { return HarmonyRenderItemType::PAREN; }

private:
    static constexpr double inner_padding = 0.05;
    static constexpr double outer_padding = 0.1;
};

struct TextSegment : HarmonyRenderItemCommon {
    double width() const;
    double cap_height() const;
    RectF bounding_rect() const;
    RectF tight_bounding_rect() const;

    inline void set_text(const loia::String &t) { text_ = t; }

    inline const loia::String &text() const noexcept { return text_; }

    inline const engrave::base::draw::Font &font() const noexcept { return font_; }

    void set_font(const engrave::base::draw::Font &f);

    inline double left_padding() const noexcept { return 0.0; }

    inline double right_padding() const noexcept { return 0.0; }

    inline double height() const { return tight_bounding_rect().height(); }

    inline HarmonyRenderItemType type() const noexcept { return HarmonyRenderItemType::TEXT; }

    inline TextSegment(const loia::String &s, const engrave::base::draw::Font &f, double input_x, double input_y, bool align)
        : HarmonyRenderItemCommon(align, input_x, input_y) {
        set_text(s);
        set_font(f);
    }

private:
    engrave::base::draw::Font font_;
    loia::String text_;
};

struct HarmonyRenderItem {
    using trivially_relocatable_self = HarmonyRenderItem;
    using Payload = loia::Variant<TextSegment, ChordSymbolParen>;

    inline HarmonyRenderItem(TextSegment seg) noexcept : payload_(loia::move(seg)) {}

    inline HarmonyRenderItem(ChordSymbolParen paren) noexcept : payload_(loia::move(paren)) {}

    HarmonyRenderItem(const HarmonyRenderItem &) = delete;
    HarmonyRenderItem &operator=(const HarmonyRenderItem &) = delete;
    HarmonyRenderItem(HarmonyRenderItem &&) noexcept = default;
    HarmonyRenderItem &operator=(HarmonyRenderItem &&) noexcept = default;
    ~HarmonyRenderItem() noexcept = default;

    inline PointF pos() const noexcept {
        return loia::visit([](const auto &item) noexcept { return item.pos(); }, payload_);
    }

    inline double x() const noexcept {
        return loia::visit([](const auto &item) noexcept { return item.x(); }, payload_);
    }

    inline double y() const noexcept {
        return loia::visit([](const auto &item) noexcept { return item.y(); }, payload_);
    }

    inline void movex(double v) noexcept {
        loia::visit([v](auto &item) noexcept { item.movex(v); }, payload_);
    }

    inline void movey(double v) noexcept {
        loia::visit([v](auto &item) noexcept { item.movey(v); }, payload_);
    }

    inline void setx(double v) noexcept {
        loia::visit([v](auto &item) noexcept { item.setx(v); }, payload_);
    }

    inline void sety(double v) noexcept {
        loia::visit([v](auto &item) noexcept { item.sety(v); }, payload_);
    }

    inline void set_offset(const PointF &p) noexcept {
        loia::visit([&p](auto &item) noexcept { item.set_offset(p); }, payload_);
    }

    inline bool align() const noexcept {
        return loia::visit([](const auto &item) noexcept { return item.align(); }, payload_);
    }

    inline double height() const {
        return loia::visit([](const auto &item) { return item.height(); }, payload_);
    }

    inline RectF bounding_rect() const {
        return loia::visit([](const auto &item) { return item.bounding_rect(); }, payload_);
    }

    inline RectF tight_bounding_rect() const {
        return loia::visit([](const auto &item) { return item.tight_bounding_rect(); }, payload_);
    }

    inline double left_padding() const {
        return loia::visit([](const auto &item) { return item.left_padding(); }, payload_);
    }

    inline double right_padding() const {
        return loia::visit([](const auto &item) { return item.right_padding(); }, payload_);
    }

    inline HarmonyRenderItemType type() const noexcept { return static_cast<HarmonyRenderItemType>(payload_.index()); }

    inline TextSegment *as_text() noexcept { return loia::get_if<TextSegment>(&payload_); }

    inline const TextSegment *as_text() const noexcept { return loia::get_if<TextSegment>(&payload_); }

    inline ChordSymbolParen *as_paren() noexcept { return loia::get_if<ChordSymbolParen>(&payload_); }

    inline const ChordSymbolParen *as_paren() const noexcept { return loia::get_if<ChordSymbolParen>(&payload_); }

    inline Payload &payload() noexcept { return payload_; }

    inline const Payload &payload() const noexcept { return payload_; }

private:
    Payload payload_;
};

struct HarmonyRenderItems {
    using trivially_relocatable_self = HarmonyRenderItems;

    HarmonyRenderItems() noexcept = default;
    HarmonyRenderItems(const HarmonyRenderItems &) = delete;
    HarmonyRenderItems &operator=(const HarmonyRenderItems &) = delete;
    HarmonyRenderItems(HarmonyRenderItems &&) noexcept = default;
    HarmonyRenderItems &operator=(HarmonyRenderItems &&) noexcept = default;
    ~HarmonyRenderItems() noexcept = default;

    inline const loia::Vec<HarmonyRenderItem> &value() const noexcept { return items_; }

    inline loia::Vec<HarmonyRenderItem> &mut_value() noexcept { return items_; }

    inline const loia::Vec<HarmonyRenderItem> &operator()() const noexcept { return items_; }

    inline bool empty() const noexcept { return items_.empty(); }

    inline loia::usize size() const noexcept { return items_.size(); }

    inline HarmonyRenderItem &front() noexcept { return items_.front(); }

    inline const HarmonyRenderItem &front() const noexcept { return items_.front(); }

    inline HarmonyRenderItem &back() noexcept { return items_.back(); }

    inline const HarmonyRenderItem &back() const noexcept { return items_.back(); }

    inline HarmonyRenderItem &operator[](loia::usize i) noexcept { return items_[i]; }

    inline const HarmonyRenderItem &operator[](loia::usize i) const noexcept { return items_[i]; }

    inline auto begin() noexcept { return items_.begin(); }

    inline auto end() noexcept { return items_.end(); }

    inline auto begin() const noexcept { return items_.begin(); }

    inline auto end() const noexcept { return items_.end(); }

    void clear() noexcept;
    void push(HarmonyRenderItem item);
    void append(HarmonyRenderItems &&source);

private:
    loia::Vec<HarmonyRenderItem> items_;
};

//---------------------------------------------------------
//   @@ HarmonyInfo
//      Contains all identifying information for a chord. The Harmony DOM class can have many of these
//      as polychords
//
//   @P bassTpc_       int             bass note as "tonal pitch class"
//   @P rootTpc_       int             root note as "tonal pitch class"
//   @P id_            int             harmony identifier
//   @P textName_      String          plaintext representation of chord
//   @P parsedChord_   ParsedChord*    parsed representation of the plaintext chord
//---------------------------------------------------------

struct HarmonyInfo {
    inline HarmonyInfo(Score *score) : score_(score) {}

    inline int id() const { return id_; }

    inline void set_id(int v) { id_ = v; }

    inline int root_tpc() const { return root_tpc_; }

    inline void set_root_tpc(int v) { root_tpc_ = v; }

    inline int bass_tpc() const { return bass_tpc_; }

    inline void set_bass_tpc(int v) { bass_tpc_ = v; }

    inline loia::String text_name() const { return text_name_; }

    inline void set_text_name(const loia::String &v) { text_name_ = v; }

    const ChordList *chord_list() const;

    const ChordDescription *descr() const;
    const ChordDescription *descr(const loia::String &, const ParsedChord *pc = 0) const;
    const ChordDescription *get_description();
    const ChordDescription *get_description(const loia::String &, const ParsedChord *pc = 0);
    const ChordDescription *generate_description();

    inline ParsedChord *reset_parsed_chord() { return &parsed_chord_.emplace(); }

    inline const ParsedChord *parsed_chord() const { return parsed_chord_ ? &*parsed_chord_ : nullptr; }

    ParsedChord *get_parsed_chord();

    bool has_modifiers() const;

private:
    int id_ = -1;                     // >0 = id of matched chord from chord list, if applicable
                                      // -1 = invalid chord
                                      // <-10000 = private id of generated chord or matched chord with no id
    int root_tpc_ = Tpc::TPC_INVALID; // root note for chord
    int bass_tpc_ = Tpc::TPC_INVALID; // bass note or chord bass; used for "slash" chords
                                      // or notation of bass note in chord

    loia::String text_name_;                   // name recognized from chord list, read from score file, or constructed from imported source
                                               // Also stores the whole RNA string to be rendered
    loia::Optional<ParsedChord> parsed_chord_; // parsed form of chord
    Score *score_ = nullptr;
};

//---------------------------------------------------------
//   @@ Harmony
//      This DOM class represents the chord symbol in the score. It contains the necessary information to
//      layout standard chords and polychords
//---------------------------------------------------------

struct Harmony final : TextBase {
    friend struct TxTraits<Harmony>;
private:
    Harmony(Harmony &&) noexcept = default;

    DECLARE_CLASSOF(ElementType::HARMONY)

public:
    Harmony(EngravingObject *parent = 0); // Segment or FretDiagram
    Harmony(const Harmony &);

    inline void clear_dom_links_for_tx() noexcept {
        realized_harmony_.set_harmony(nullptr);
        EngravingItem::clear_dom_links_for_tx();
    }

    inline void rebind_realized_harmony_after_restore() noexcept { realized_harmony_.set_harmony(this); }

    int id() const; // WILL BE DEPRECATED AFTER RelaizedHarmony IS UPDATED

    inline bool play() const { return play_; }

    inline void set_bass_case(NoteCaseType c) {
        before_write();
        bass_case_ = c;
    }

    inline NoteCaseType bass_case() const { return bass_case_; }

    inline void set_root_case(NoteCaseType c) {
        before_write();
        root_case_ = c;
    }

    inline NoteCaseType root_case() const { return root_case_; }

    Segment *get_parent_seg() const;
    FretDiagram *get_parent_fret_diagram() const;
    Harmony *find_next() const;
    Harmony *find_prev() const;
    Fraction ticks_till_next(int utick, bool stop_at_measure_end = false) const;

    RealizedHarmony &realized_harmony();
    RealizedHarmony get_realized_harmony() const;

    bool is_playable_impl() const;

    bool is_realizable() const;
    bool is_in_fret_box() const;

    int bass_tpc() const; // WILL BE DEPRECATED AFTER RelaizedHarmony IS UPDATED
    int root_tpc() const; // WILL BE DEPRECATED AFTER RelaizedHarmony IS UPDATED
    void add_degree(const HDegree &d);
    const loia::Vec<HDegree> &degree_list() const;

    inline HarmonyType harmony_type() const { return harmony_type_; }

    void set_harmony_type(HarmonyType val);

    const ParsedChord *parsed_form(); // WILL BE DEPRECATED AFTER RelaizedHarmony IS UPDATED

    void after_read();
    void render();
    void set_plain_text_impl(PlainText text);

    inline bool is_polychord() const { return chords_.size() > 1; }

    inline const auto &chords() const { return chords_; }

    inline auto &chords() { return chords_; }

    inline HarmonyInfo *add_chord() {
        chords_.push_back(loia::make_box<HarmonyInfo>(score()));
        return chords_.back().get();
    }

    bool has_modifiers() const;

    struct DisplayAction {
        enum struct Kind { TEXT, SET, COMMAND, RESET, NOMINAL_ADJUST, PAREN };
        Kind kind = Kind::TEXT;
        RenderAction command;
        loia::String text;
        int font_idx = 0;
        double scale = 1.0;
        bool literal = false;
    };

    // Retain positioning commands for layout while deriving all text from source.
    loia::String display_name(loia::Vec<loia::Vec<DisplayAction>> *chords = nullptr) const;
    loia::String display_text() const;
    loia::String harmony_name() const;

    double base_line_impl() const;
    void spatium_changed_impl(double old_value, double new_value);
    void local_spatium_changed_impl(double old_value, double new_value);
    void set_harmony(const loia::String &s);

    void change_property_impl(Pid id, const PropertyValue &v, PropertyFlags ps);
    PropertyValue get_property_impl(Pid property_id) const;
    bool set_property_impl(Pid property_id, const PropertyValue &v);
    PropertyValue property_default_impl(Pid id) const;

    double mag_impl() const;

    inline double bass_scale() const { return bass_scale_; }

    inline void set_bass_scale(double v) {
        before_write();
        bass_scale_ = v;
    }

    void set_color_impl(const Color &color);

    inline bool do_not_stack_modifiers() const { return do_not_stack_modifiers_; }

    NoteCaseType root_render_case(const HarmonyInfo *info) const;
    NoteCaseType bass_render_case() const;

    inline FontStyle font_style_impl() const { return font_style_; }

    inline loia::String family_impl() const { return font_family_; }

    inline double size_impl() const { return font_size_; }

    inline void set_font_style_impl(const FontStyle &val) {
        before_write();
        font_style_ = val;
    }

    inline void set_family_impl(const loia::String &val) {
        before_write();
        font_family_ = val;
    }

    inline void set_size_impl(const double &val) {
        before_write();
        font_size_ = val;
    }

    struct LayoutData : public TextBase::LayoutData {
        ld_field<double> harmony_height = {"[Harmony] harmonyHeight", 0.0}; // used for calculating the height is frame while editing.
        ld_field<loia::Vec<LineF>> polychord_divider_lines = {"[Harmony] polychordDividerLine", loia::Vec<LineF>()};
        ld_field<double> polychord_divider_offset = {"[Harmony] polychordDividerOffset", 0.0};
        ld_field<double> baseline = {"[Harmony] baseline", 0.0};
        ld_field<loia::Vec<engrave::base::draw::Font>> font_list = "[Harmony] fontList"; // temp values used in render()
        HarmonyRenderItems render_item_list;
    };
    DECLARE_LAYOUTDATA_METHODS(Harmony)

private:
    friend struct PropertyDispatch;

    loia::Vec<loia::Box<HarmonyInfo>> chords_;

    const loia::Vec<const ChordDescription *> parse_harmony(const loia::String &s, bool syntax_only = false);
    const ChordDescription *parse_single_harmony(const loia::String &s, HarmonyInfo *info, bool syntax_only = false);

    Sid get_property_style_impl(Pid) const;

    Harmony *find_in_seg(Segment *seg) const;

    bool is_misspelled_ = false;                       // show spell check warning
    HarmonyType harmony_type_ = HarmonyType::STANDARD; // used to control rendering, transposition, export, etc.

    RealizedHarmony realized_harmony_; // the realized harmony used for playback

    loia::Vec<HDegree> degree_list_;

    bool play_ = true; // whether or not to play back the harmony
    bool do_not_stack_modifiers_ = false;

    NoteCaseType root_case_ = NoteCaseType::AUTO;
    NoteCaseType bass_case_ = NoteCaseType::AUTO; // case as typed

    double bass_scale_ = 1.0;

    // Overridden textbase properties to apply to whole item
    double font_size_ = 10.0;
    loia::String font_family_ = "";
    FontStyle font_style_;
};

inline Harmony *to_harmony(EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_harmony());
    return static_cast<Harmony *>(e);
}

inline const Harmony *to_harmony(const EngravingObject *e) {
    LOIA_DEBUG_ASSERT(!e || e->is_harmony());
    return static_cast<const Harmony *>(e);
}
} // namespace engrave::score

// SPDX-License-Identifier: GPL-3.0-only

export namespace engrave::score {
// Callers resolve the source key, including a mapped origin for display copies.
loia::String harmony_display_name(const Harmony &harmony, Key source_key, loia::Vec<loia::Vec<Harmony::DisplayAction>> *output = nullptr);
} // namespace engrave::score
