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

#include "lyrics.h"

#include "../editing/navigation.h"
#include "chordrest.h"
#include "engraving/style/styletypes.h"
#include "log.h"
#include "measure.h"
#include "score.h"
#include "segment.h"
#include "staff.h"
#include "text.h"
#include "utils.h"

using namespace mu;
using namespace mu::engraving;

namespace mu::engraving {
//---------------------------------------------------------
//   lyricsElementStyle
//---------------------------------------------------------

static const ElementStyle lyrics_element_style = ElementStyle::of(StyledProperty{Sid::LYRICS_PLACEMENT, Pid::PLACEMENT},
                                                                  StyledProperty{Sid::LYRICS_AVOID_BARLINES, Pid::AVOID_BARLINES});

//---------------------------------------------------------
//   Lyrics
//---------------------------------------------------------

Lyrics::Lyrics(DummyParentOr<ChordRest> parent) : TextBase(ElementType::LYRICS, parent, TextStyleType::LYRICS_ODD, ElementFlag::ON_STAFF) {
    init_element_style(&::mu::engraving::lyrics_element_style);
    verse_ = 0;
    ticks_ = Fraction(0, 1);
    syllabic_ = LyricsSyllabic::SINGLE;
}

Lyrics::Lyrics(const Lyrics &l) : TextBase(l) {
    verse_ = l.verse_;
    ticks_ = l.ticks_;
    syllabic_ = l.syllabic_;
    if (is_checkpoint_copy_active()) {
        separator_ = l.separator_;
        need_remove_invalid_segments_ = l.need_remove_invalid_segments_;
        avoid_barlines_ = l.avoid_barlines_;
    }
}

Lyrics::~Lyrics() {
    if (LyricsLine *separ = resolve(separator_)) {
        remove(separ);
        delete separ;
    } else {
        separator_ = {};
    }
}

LyricsLine *Lyrics::separator() const { return resolve(separator_); }

void Lyrics::set_separator(LyricsLine *s) { separator_ = EngravingObject::dom_handle(s); }

//---------------------------------------------------------
//   add
//---------------------------------------------------------

void Lyrics::add_impl(EngravingItem *el) {
    if (el->is_lyrics_line()) {
        LyricsLine *separator = to_lyrics_line(el);
        separator_ = EngravingObject::dom_handle(separator);
        score()->add_unmanaged_spanner(separator);
    } else {
        LOGD("Lyrics::add: unknown element %s", el->type_name());
    }
}

//---------------------------------------------------------
//   remove
//---------------------------------------------------------

void Lyrics::remove_impl(EngravingItem *el) {
    if (el->is_lyrics_line()) {
        // only if separator still exists and is the right one
        if (LyricsLine *separ = resolve(separator_); separ && el == separ) {
            // Lyrics::remove() and LyricsLine::removeUnmanaged() call each other;
            // be sure each finds a clean context
            separator_ = {};
            separ->remove_unmanaged();
        }
    } else {
        LOGD("Lyrics::remove: unknown element %s", el->type_name());
    }
}

//---------------------------------------------------------
//   isMelisma
//---------------------------------------------------------

bool Lyrics::is_melisma() const { return ticks_ > Fraction(0, 1) || (separator() && source_melisma()); }

bool Lyrics::source_melisma() const {
    // entered as melisma using underscore?
    if (ticks_ > Fraction(0, 1)) {
        return true;
    }

    // hyphenated?
    // if so, it is a melisma only if there is no lyric in same verse on next CR
    if (syllabic_ == LyricsSyllabic::BEGIN || syllabic_ == LyricsSyllabic::MIDDLE) {
        // find next CR and check for existence of lyric in same verse and placement (in any voice)
        const ChordRest *cr = chord_rest();
        if (cr) {
            const Segment *s = cr->segment()->next1();
            const track_idx_t strack = staff_idx() * ::mu::engraving::voices;
            const track_idx_t etrack = strack + ::mu::engraving::voices;
            const track_idx_t lyr_track = track();
            const ChordRest *lyr_voice_next_cr = s ? s->next_chord_rest(lyr_track) : nullptr;
            for (track_idx_t track = strack; track < etrack; ++track) {
                const ChordRest *track_next_cr = s ? s->next_chord_rest(track) : nullptr;
                if (track_next_cr) {
                    if (lyr_track != track && lyr_voice_next_cr && !lyr_voice_next_cr->lyrics(verse_, placement()) &&
                        lyr_voice_next_cr->tick() < track_next_cr->tick()) {
                        // There is an intermediary note in a different voice, this is a melisma
                        return true;
                    }
                    if (track_next_cr->lyrics(verse_, placement())) {
                        // Next note has lyrics, not a melisma just a dash
                        return false;
                    }
                }
            }
            return true;
        }
    }

    // default - not a melisma
    return false;
}

//---------------------------------------------------------
//   endTick
//---------------------------------------------------------

Fraction Lyrics::end_tick() const { return segment()->tick() + ticks(); }

//---------------------------------------------------------
//   drop
//---------------------------------------------------------

void Lyrics::adjust_previous() {
    Lyrics *prev = Navigation::prev_lyrics(to_lyrics(this));
    if (prev && prev->ticks().is_not_zero()) {
        // search for lyric spanners to split at this point if necessary
        if (prev->tick() + prev->ticks() >= tick()) {
            // the previous lyric has a spanner attached that goes through this one
            // we need to shorten it
            Segment *s = score()->tick2segment(tick());
            if (s) {
                s = s->prev1(SegmentType::CHORD_REST);
                if (s->tick() > prev->tick()) {
                    prev->change_property(Pid::LYRIC_TICKS, s->tick() - prev->tick());
                } else {
                    prev->change_property(Pid::LYRIC_TICKS, Fraction::eps());
                }
            }
        }
        prev->set_need_remove_invalid_segments();
        prev->trigger_layout();
    }
}

void Lyrics::set_need_remove_invalid_segments() { need_remove_invalid_segments_ = true; }

//---------------------------------------------------------
//   removeFromScore
//---------------------------------------------------------

void Lyrics::remove_from_score() {
    if (ticks_.is_not_zero()) {
        // clear melismaEnd flag from end cr
        ChordRest *ecr = score()->find_cr(end_tick(), track());
        if (ecr) {
            ecr->set_melisma_end(false);
        }
    }

    if (!plain_text().empty()) {
        PartialLyricsLine *partial_dash = find_prev_partial_lyrics_line_dash(this);
        if (partial_dash) {
            score()->remove_element_linked(partial_dash);
        }
    }

    if (LyricsLine *separ = resolve(separator_)) {
        separator_ = {};
        separ->remove_unmanaged();
        delete separ;
    }
    Lyrics *prev = Navigation::prev_lyrics(this);
    if (prev) {
        // check to make sure we haven't created an invalid segment by deleting this lyric
        prev->set_need_remove_invalid_segments();
    }
}

//---------------------------------------------------------
//   getProperty
//---------------------------------------------------------

PropertyValue Lyrics::get_property_impl(Pid property_id) const {
    switch (property_id) {
        case Pid::SYLLABIC: return int(syllabic_);
        case Pid::LYRIC_TICKS: return ticks_;
        case Pid::VERSE: return verse_;
        case Pid::AVOID_BARLINES: return avoid_barlines_;
        default: return TextBase::get_property_impl(property_id);
    }
}

//---------------------------------------------------------
//   setProperty
//---------------------------------------------------------

bool Lyrics::set_property_impl(Pid property_id, const PropertyValue &v) {
    ChordRest *scr = nullptr;
    ChordRest *ecr = nullptr;

    switch (property_id) {
        case Pid::PLACEMENT: {
            PlacementV new_val = v.value<PlacementV>();
            if (new_val != placement()) {
                if (Lyrics *l = Navigation::prev_lyrics(this)) {
                    l->set_need_remove_invalid_segments();
                }
                if (Navigation::next_lyrics(this)) {
                    set_need_remove_invalid_segments();
                }
                set_placement(new_val);
            }
        } break;
        case Pid::SYLLABIC: syllabic_ = LyricsSyllabic(v.to_int()); break;
        case Pid::LYRIC_TICKS:
            if (ticks_.is_not_zero()) {
                // clear melismaEnd flag from previous end cr
                // this might be premature, as there may be other melismas ending there
                // but flag will be generated correctly on layout
                // TODO: after inserting a measure,
                // endTick info is wrong.
                // Somehow we need to fix this.
                // See https://musescore.org/en/node/285304 and https://musescore.org/en/node/311289
                ecr = score()->find_cr(end_tick(), track());
                if (ecr) {
                    ecr->set_melisma_end(false);
                }
            }
            scr = score()->find_cr(tick(), track());
            ticks_ = v.value<Fraction>();
            if (scr && ticks_ <= scr->ticks()) {
                // if no ticks, we have to relayout in order to remove invalid melisma segments
                set_need_remove_invalid_segments();
            }
            break;
        case Pid::VERSE: {
            if (Lyrics *l = Navigation::prev_lyrics(this)) {
                l->set_need_remove_invalid_segments();
            }
            bool follow_text_style = get_property(Pid::TEXT_STYLE) == property_default(Pid::TEXT_STYLE);
            verse_ = v.to_int();
            if (follow_text_style) {
                set_property(Pid::TEXT_STYLE, property_default(Pid::TEXT_STYLE));
            }
            break;
        }
        case Pid::AVOID_BARLINES: avoid_barlines_ = v.to_bool(); break;
        case Pid::VISIBLE: set_visible(v.to_bool()); break;
        default:
            if (!TextBase::set_property_impl(property_id, v)) {
                return false;
            }
            break;
    }
    trigger_layout();
    return true;
}

//---------------------------------------------------------
//   propertyDefault
//---------------------------------------------------------

PropertyValue Lyrics::property_default_impl(Pid id) const {
    switch (id) {
        case Pid::TEXT_STYLE: return is_even() ? TextStyleType::LYRICS_EVEN : TextStyleType::LYRICS_ODD;
        case Pid::PLACEMENT: return style().style_v(Sid::LYRICS_PLACEMENT);
        case Pid::SYLLABIC: return int(LyricsSyllabic::SINGLE);
        case Pid::LYRIC_TICKS: return Fraction(0, 1);
        case Pid::VERSE: return 0;
        case Pid::AVOID_BARLINES: return style().style_b(Sid::LYRICS_AVOID_BARLINES);
        case Pid::POSITION:
            if (is_melisma()) {
                return style().style_v(Sid::LYRICS_MELISMA_ALIGN).value<Align>().horizontal;
            }
        // fall through
        default: return TextBase::property_default_impl(id);
    }
}

void Lyrics::trigger_layout_impl() const {
    if (LyricsLine *separ = separator()) {
        // The separator may extend to next system(s), so we must use Spanner::triggerLayout()
        separ->trigger_layout();
    } else {
        // In this case is ok to use EngravingItem::triggerLayout()
        EngravingItem::trigger_layout_impl();
    }
}

double Lyrics::y_relative_to_staff() const {
    const double y_off = staff_offset_y();
    return pos().y() + chord_rest()->pos().y() + y_off;
}

void Lyrics::set_y_relative_to_staff(double y) {
    const double y_off = staff_offset_y();
    mutldata()->set_pos_y(y - chord_rest()->pos().y() - y_off);
}

//---------------------------------------------------------
//   forAllLyrics
//---------------------------------------------------------

void Score::for_all_lyrics(loia::FnRef<void(Lyrics *)> f) {
    for (Segment *s = first_segment(SegmentType::CHORD_REST); s; s = s->next1(SegmentType::CHORD_REST)) {
        for (EngravingItem *e : s->elist()) {
            if (e) {
                for (Lyrics *l : to_chord_rest(e)->lyrics()) {
                    f(l);
                }
            }
        }
    }
}

//---------------------------------------------------------
//   undoChangeProperty
//---------------------------------------------------------

void Lyrics::change_property_impl(Pid id, const PropertyValue &v, PropertyFlags ps) {
    if (id == Pid::VERSE && verse() != v.to_int()) {
        PartialLyricsLine *prev_partial = find_prev_partial_lyrics_line_dash(this);

        for (Lyrics *l : chord_rest()->lyrics()) {
            if (l->verse() == v.to_int()) {
                // verse already exists, swap
                l->TextBase::change_property_impl(id, verse(), ps);
                const PlacementV p = l->placement();
                l->TextBase::change_property_impl(Pid::PLACEMENT, placement(), ps);
                TextBase::change_property_impl(Pid::PLACEMENT, p, ps);
                break;
            }
        }
        TextBase::change_property_impl(id, v, ps);
        if (prev_partial && prev_partial->verse() != v.to_int()) {
            // Skip logic to update Lyrics by calling parent class
            prev_partial->LyricsLine::change_property_impl(id, v, ps);
        }
        return;
    } else if (id == Pid::VISIBLE && separator()) {
        separator()->change_property(Pid::VISIBLE, v.to_bool(), ps);
    }

    TextBase::change_property_impl(id, v, ps);
}

//---------------------------------------------------------
//   reset
//---------------------------------------------------------

void Lyrics::reset_impl() {
    reset_property_linked(Pid::CENTER_BETWEEN_STAVES);
    TextBase::reset_impl();
}

//---------------------------------------------------------
//   removeInvalidSegments
//
// Remove lyric-final melisma lines and reset the alignment of the lyric
//---------------------------------------------------------

void Lyrics::remove_invalid_segments() {
    need_remove_invalid_segments_ = false;
    const Measure *meas = measure();
    const ChordRest *end_chord = score()->find_cr(end_tick(), track());
    const ChordRest *last_chord_rest = meas ? meas->last_chord_rest(track()) : nullptr;
    if (end_chord == last_chord_rest && last_chord_rest && last_chord_rest->has_following_jump_item()) return;
    if (chord_rest() && source_melisma() && ticks_ < chord_rest()->ticks()) {
        set_ticks(Fraction(0, 1));
        if (LyricsLine *separ = resolve(separator_)) {
            separator_ = {};
            separ->set_ticks(Fraction(0, 1));
            separ->remove_unmanaged();
            delete separ;
        }
        if (syllabic_ == LyricsSyllabic::BEGIN || syllabic_ == LyricsSyllabic::SINGLE) {
            change_property(Pid::SYLLABIC, int(LyricsSyllabic::SINGLE));
        } else {
            change_property(Pid::SYLLABIC, int(LyricsSyllabic::END));
        }
        set_position(property_default(Pid::POSITION).value<AlignH>());
    }
}
} // namespace mu::engraving
