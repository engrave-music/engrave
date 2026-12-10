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

#include <loia/string.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "textbase.h"

namespace mu::engraving {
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
