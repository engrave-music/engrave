module engrave.score.dom;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.editing;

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

namespace engrave::score {
//---------------------------------------------------------
//   LyricsLine
//---------------------------------------------------------

static const ElementStyle lyrics_line_element_style = ElementStyle::of(StyledProperty{Sid::LYRICS_DASH_LINE_THICKNESS, Pid::LINE_WIDTH});

LyricsLine::LyricsLine(DummyParentOr<EngravingItem> parent) : LyricsLine(ElementType::LYRICSLINE, parent) {
    init_element_style_as<LyricsLine>(&::engrave::score::lyrics_line_element_style);
}

LyricsLine::LyricsLine(const EngravingItem *parent)
    : LyricsLine(ElementType::LYRICSLINE,
                 parent && parent->score() ? rendering::score::LayoutDataStore::active_layout_dummy(parent->score()) : nullptr) {
    if (parent) {
        set_layout_owner(*parent);
    }
    init_element_style_as<LyricsLine>(&::engrave::score::lyrics_line_element_style);
}

LyricsLine::LyricsLine(const ElementType &type, DummyParentOr<EngravingItem> parent, ElementFlags f) : SLine(type, parent, f) {
    set_diagonal(false);
}

LyricsLine::LyricsLine(const LyricsLine &g) : LyricsLine(ElementType::LYRICSLINE, g) {}

LyricsLine::LyricsLine(ElementType type, const LyricsLine &g) : SLine(type, g) {
    if (is_tx_snapshot_active()) {
        next_lyrics_ = g.next_lyrics_;
    }
}

Lyrics *LyricsLine::next_lyrics() const { return resolve(next_lyrics_); }

void LyricsLine::set_next_lyrics(Lyrics *l) {
    before_write();
    next_lyrics_ = EngravingObject::dom_handle(l);
}

LyricsLine::LayoutData::~LayoutData() noexcept {
    if (!segments.empty() && item_) {
        const auto *owner = static_cast<const Spanner *>(item_);
        for (LyricsLineSegmentData &seg : segments) {
            if (seg.system) {
                seg.system->remove_spanner_refs(owner);
                seg.system = nullptr;
            }
        }
    }
}

const loia::Vec<LyricsLineSegmentData> &LyricsLine::lyrics_segments() const {
    static const loia::Vec<LyricsLineSegmentData> empty;
    return is_layout_data_current() ? ldata()->segments : empty;
}

LyricsLineSegmentData *LyricsLine::lyrics_segment_at(loia::usize idx) {
    if (!is_layout_data_current()) return nullptr;
    auto &segs = mutldata()->segments;
    return idx < segs.size() ? &segs[idx] : nullptr;
}

const LyricsLineSegmentData *LyricsLine::lyrics_segment_at(loia::usize idx) const {
    const auto &segs = lyrics_segments();
    return idx < segs.size() ? &segs[idx] : nullptr;
}

int LyricsLine::verse() const {
    if (is_partial_lyrics_line()) {
        return to_partial_lyrics_line(this)->verse();
    }
    return lyrics()->verse();
}

bool LyricsLine::lyrics_place_above() const {
    if (is_partial_lyrics_line()) {
        return place_above();
    }
    return lyrics()->place_above();
}

bool LyricsLine::lyrics_add_to_skyline() const {
    if (is_partial_lyrics_line()) {
        return add_to_skyline();
    }
    return lyrics()->add_to_skyline();
}

double LyricsLine::line_spacing() const {
    if (is_partial_lyrics_line()) {
        const Lyrics *lyr = to_partial_lyrics_line(this)->find_adjacent_lyrics_or_default();
        return lyr ? lyr->line_spacing() : 0.0;
    }
    return lyrics()->line_spacing();
}

double LyricsLine::base_line_shift() const {
    if (is_end_melisma()) {
        return -0.5 * absolute_from_spatium(line_width());
    }
    const Lyrics *lyr = is_partial_lyrics_line() ? to_partial_lyrics_line(this)->find_adjacent_lyrics_or_default() : lyrics();
    if (!lyr) {
        return 0.0;
    }
    return -style().style_d(Sid::LYRICS_DASH_YPOS_RATIO) * lyr->font_metrics().x_height();
}

//---------------------------------------------------------
//   removeUnmanaged
//    same as Spanner::removeUnmanaged(), but in addition, remove from hosting Lyrics
//---------------------------------------------------------

void LyricsLine::remove_unmanaged_impl() {
    before_write();
    Spanner::remove_unmanaged_impl();
    if (lyrics()) {
        lyrics()->remove(this);
    }
}

Lyrics *LyricsLine::lyrics() const {
    if (is_partial_lyrics_line()) {
        return static_cast<const PartialLyricsLine *>(this)->lyrics_impl();
    }
    return to_lyrics(ownership_parent());
}

bool LyricsLine::is_end_melisma() const {
    if (is_partial_lyrics_line()) {
        return static_cast<const PartialLyricsLine *>(this)->is_end_melisma_impl();
    }
    Lyrics *l = to_lyrics(ownership_parent());
    return l && l->ticks().is_not_zero();
}

//---------------------------------------------------------
//   setProperty
//---------------------------------------------------------

void LyricsLine::apply_lyrics_span(Fraction length) {
    if (ownership_parent() && ownership_parent()->is_lyrics() && is_end_melisma()) {
        auto &lyrics = *to_lyrics(ownership_parent());
        mutate_lyric_ticks(lyrics, lyrics.ticks() + length - ticks());
    }
    set_ticks(length);
    trigger_layout();
}

bool LyricsLine::set_property_impl(Pid property_id, const engrave::score::PropertyValue &v) {
    before_write();
    switch (property_id) {
        case Pid::SPANNER_TICKS: apply_lyrics_span(v.value<Fraction>()); return true;
        default:
            if (!SLine::set_property_impl(property_id, v)) {
                return false;
            }
            break;
    }
    trigger_layout();
    return true;
}

PropertyValue LyricsLine::property_default_impl(Pid id) const {
    switch (id) {
        case Pid::LINE_WIDTH: return style_value(Pid::LINE_WIDTH, get_property_style(Pid::LINE_WIDTH));
        default: return SLine::property_default_impl(id);
    }
}

Sid LyricsLine::get_property_style_impl(Pid property_id) const {
    if (property_id == Pid::LINE_WIDTH) {
        return is_end_melisma() ? Sid::LYRICS_LINE_THICKNESS : Sid::LYRICS_DASH_LINE_THICKNESS;
    }

    return SLine::get_property_style_impl(property_id);
}

void LyricsLine::do_compute_end_element_impl() {
    if (!is_end_melisma()) {
        Spanner::do_compute_end_element_impl();
        return;
    }

    set_end_element(score()->find_chord_rest_ending_before_tick_in_track(tick2(), track()));

    if (!end_element()) {
        set_end_element(score()->find_chord_rest_ending_before_tick_in_staff(tick2(), track2staff(track())));
    }
}

//=========================================================
//   PartialLyricsLine
//=========================================================

static const ElementStyle partial_lyrics_line_element_style = ElementStyle::of(
    StyledProperty{Sid::LYRICS_DASH_LINE_THICKNESS, Pid::LINE_WIDTH}, StyledProperty{Sid::LYRICS_PLACEMENT, Pid::PLACEMENT});

PartialLyricsLine::PartialLyricsLine(DummyParentOr<EngravingItem> parent) : LyricsLine(ElementType::PARTIAL_LYRICSLINE, parent) {
    set_generated(false);
    init_element_style(&::engrave::score::partial_lyrics_line_element_style);
}

PartialLyricsLine::PartialLyricsLine(const PartialLyricsLine &other) : LyricsLine(ElementType::PARTIAL_LYRICSLINE, other) {
    is_end_melisma_ = other.is_end_melisma_;
    center_between_staves_ = other.center_between_staves_;
    if (is_tx_snapshot_active()) {
        verse_ = other.verse_;
    }
}

PropertyValue PartialLyricsLine::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::VERSE: return verse_;
        case Pid::CENTER_BETWEEN_STAVES: return center_between_staves();
        default: return LyricsLine::get_property_impl(property_id);
    }
}

bool PartialLyricsLine::set_property_impl(Pid property_id, const PropertyValue &val) {
    before_write();
    switch (property_id) {
        case Pid::VERSE: set_verse(val.to_int()); break;
        case Pid::CENTER_BETWEEN_STAVES: set_center_between_staves(val.value<AutoOnOff>()); break;
        default: return LyricsLine::set_property_impl(property_id, val);
    }

    trigger_layout();

    return true;
}

PropertyValue PartialLyricsLine::property_default_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::VERSE: return 0;
        case Pid::CENTER_BETWEEN_STAVES: return AutoOnOff::AUTO;
        default: return LyricsLine::property_default_impl(property_id);
    }
}

void PartialLyricsLine::reset_impl() {
    before_write();
    reset_property_linked(Pid::CENTER_BETWEEN_STAVES);
    LyricsLine::reset_impl();
}

Sid PartialLyricsLine::get_property_style_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::PLACEMENT: return Sid::LYRICS_PLACEMENT;
        default: return LyricsLine::get_property_style_impl(property_id);
    }
}

void PartialLyricsLine::change_property_impl(Pid id, const PropertyValue &v, PropertyFlags ps) {
    before_write();
    if (id == Pid::VERSE && verse() != v.to_int()) {
        ChordRest *end_cr = end_element() && end_element()->is_chord_rest() ? to_chord_rest(end_element()) : nullptr;
        Lyrics *end_lyrics = nullptr;
        if (end_cr) {
            for (Lyrics *lyr : end_cr->lyrics()) {
                if (lyr->verse() == verse()) {
                    end_lyrics = lyr;
                    break;
                }
            }
        }

        LyricsLine::change_property_impl(id, v, ps);
        if (end_lyrics && end_lyrics->verse() != v.to_int()) {
            end_lyrics->change_property(id, v, ps);
        }
        return;
    }

    LyricsLine::change_property_impl(id, v, ps);
}

void PartialLyricsLine::do_compute_end_element_impl() {
    LyricsLine::do_compute_end_element_impl();

    if (start_element() && end_element() && start_element()->tick() > end_element()->tick()) {
        set_end_element(start_element());
    }
}

Lyrics *PartialLyricsLine::find_lyrics_in_previous_repeat_seg() const {
    const loia::Vec<const Measure *> measures = find_previous_repeat_measures(find_start_measure());

    for (const Measure *measure : measures) {
        Lyrics *prev = Navigation::last_lyrics_in_measure(measure->last(SegmentType::CHORD_REST), staff_idx(), verse(), placement());

        if (!prev) {
            continue;
        }

        return prev;
    }

    return nullptr;
}

Lyrics *PartialLyricsLine::find_adjacent_lyrics_or_default() const {
    Lyrics *prev = find_lyrics_in_previous_repeat_seg();
    if (prev) {
        return prev;
    }

    Lyrics *next = next_lyrics();
    if (next) {
        return next;
    }

    // If there are no adjacent lyrics, create dummy lyrics using the odd lyrics text style to get font information
    Lyrics *dummy_lyr = Factory::create_lyrics(score_->dummy());
    dummy_lyr->set_text_style_type(TextStyleType::LYRICS_ODD);
    return dummy_lyr;
}
} // namespace engrave::score
