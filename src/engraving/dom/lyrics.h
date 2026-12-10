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

#include <loia/types.h>
#include <loia/vec.h>

#include "../types/types.h"
#include "chordrest.h"
#include "line.h"
#include "measure.h"
#include "segment.h"
#include "textbase.h"

namespace mu::engraving {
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
