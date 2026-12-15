module engrave.score.editing;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.dom;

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
//    return next Chord or Rest

template <typename CR>
static CR *find_next_chord_rest(CR *cr, const ChordRestNavigateOptions &options) {
    if (!cr) {
        return nullptr;
    }

    if (cr->is_grace()) {
        const Chord *c = to_chord(cr);
        Chord *pc = to_chord(cr->ownership_parent());

        if (options.skip_grace) {
            cr = to_chord_rest(cr->ownership_parent());
        } else if (cr->is_grace_before()) {
            const auto group = pc->grace_notes_before();
            auto i = loia::find(group.begin(), group.end(), c);
            if (i == group.end()) {
                return nullptr; // unable to find self?
            }
            ++i;
            if (i != group.end()) {
                return *i;
            }
            // if this was last grace note before, return parent
            return pc;
        } else {
            const auto group = pc->grace_notes_after();
            auto i = loia::find(group.begin(), group.end(), c);
            if (i == group.end()) {
                return nullptr; // unable to find self?
            }
            ++i;
            if (i != group.end()) {
                return *i;
            }
            // if this was last grace note after, fall through to find next main note
            cr = pc;
        }
    } else { // cr is not a grace note
        if (cr->is_chord() && !options.skip_grace) {
            const Chord *c = to_chord(cr);
            if (!c->grace_notes().empty()) {
                const auto group = c->grace_notes_after();
                if (!group.empty()) {
                    return group.front();
                }
            }
        }
    }

    track_idx_t track = cr->track();
    SegmentType st = SegmentType::CHORD_REST;
    Segment *cur_seg = cr->segment();
    for (Segment *seg = cur_seg->next1_mm(st); seg; seg = seg->next1_mm(st)) {
        if (options.disable_over_repeats && !segments_are_adjacent(cur_seg, seg)) {
            return nullptr;
        }
        ChordRest *e = to_chord_rest(seg->element(track));
        if (e) {
            if (options.skip_measure_repeat_rests && e->is_rest() && e->measure()->is_measure_repeat_group(track2staff(track))) {
                continue; // these rests are not shown, skip them
            }
            if (e->is_chord() && !options.skip_grace) {
                Chord *c = to_chord(e);
                if (!c->grace_notes().empty()) {
                    const auto group = c->grace_notes_before();
                    if (!group.empty()) {
                        return group.front();
                    }
                }
            }
            return e;
        }
    }

    return nullptr;
}

ChordRest *Navigation::next_chord_rest(ChordRest *cr, const ChordRestNavigateOptions &options) { return find_next_chord_rest(cr, options); }

const ChordRest *Navigation::next_chord_rest(const ChordRest *cr, const ChordRestNavigateOptions &options) {
    return find_next_chord_rest(cr, options);
}

//    return previous Chord or Rest
//    if grace is true, include grace notes

template <typename CR>
static CR *find_prev_chord_rest(CR *cr, const ChordRestNavigateOptions &options) {
    if (!cr) {
        return nullptr;
    }

    if (cr->is_grace()) {
        const Chord *c = to_chord(cr);
        Chord *pc = to_chord(cr->ownership_parent());

        if (options.skip_grace) {
            cr = to_chord_rest(cr->ownership_parent());
        } else if (cr->is_grace_before()) {
            Chord *prev_grace = nullptr;
            bool found = false;
            for (Chord *grace : pc->grace_notes_before()) {
                if (grace == c) {
                    found = true;
                    break;
                }
                prev_grace = grace;
            }
            if (!found) {
                return nullptr; // unable to find self?
            }
            if (prev_grace) {
                return prev_grace;
            }
            // if this was first grace note before, fall through to find previous main note
            cr = pc;
        } else {
            Chord *prev_grace = nullptr;
            bool found = false;
            for (Chord *grace : pc->grace_notes_after()) {
                if (grace == c) {
                    found = true;
                    break;
                }
                prev_grace = grace;
            }
            if (!found) {
                return nullptr; // unable to find self?
            }
            if (prev_grace) {
                return prev_grace;
            }
            // if this was first grace note after, return parent
            return pc;
        }
    } else {
        //
        // cr is not a grace note
        if (cr->is_chord() && !options.skip_grace) {
            const Chord *c = to_chord(cr);
            const auto group = c->grace_notes_before();
            if (!group.empty()) {
                return group.back();
            }
        }
    }

    track_idx_t track = cr->track();
    SegmentType st = SegmentType::CHORD_REST;
    Segment *cur_seg = cr->segment();
    for (Segment *seg = cr->segment()->prev1_mm(st); seg; seg = seg->prev1_mm(st)) {
        if (options.disable_over_repeats && !segments_are_adjacent(cur_seg, seg)) {
            return nullptr;
        }

        ChordRest *e = to_chord_rest(seg->element(track));
        if (e) {
            if (options.skip_measure_repeat_rests && e->is_rest() && e->measure()->is_measure_repeat_group(track2staff(track))) {
                continue; // these rests are not shown, skip them
            }
            if (e->is_chord() && !options.skip_grace) {
                const auto group = to_chord(e)->grace_notes_after();
                if (!group.empty()) {
                    return group.back();
                }
            }
            return e;
        }
    }

    return nullptr;
}

ChordRest *Navigation::prev_chord_rest(ChordRest *cr, const ChordRestNavigateOptions &options) { return find_prev_chord_rest(cr, options); }

const ChordRest *Navigation::prev_chord_rest(const ChordRest *cr, const ChordRestNavigateOptions &options) {
    return find_prev_chord_rest(cr, options);
}

//    - find the lyric (if any) before this one (not including lines)
//    - currently used to determine the first lyric of a melisma

Lyrics *Navigation::last_lyrics_in_measure(const Segment *seg, const staff_idx_t staff_idx, const int no, const PlacementV &placement) {
    while (seg) {
        const track_idx_t strack = staff_idx * ::engrave::score::voices;
        const track_idx_t etrack = strack + ::engrave::score::voices;
        for (track_idx_t track = strack; track < etrack; ++track) {
            EngravingItem *el = seg->element(track);
            Lyrics *prev_lyrics = el && el->is_chord() ? to_chord_rest(el)->lyrics(no, placement) : nullptr;
            if (prev_lyrics) {
                return prev_lyrics;
            }
        }
        seg = seg->prev1(engrave::score::SegmentType::CHORD_REST);
    }
    return nullptr;
}

Lyrics *Navigation::prev_lyrics(const Lyrics *lyrics) {
    Segment *seg = lyrics->ownership_parent() ? lyrics->segment() : nullptr;
    if (!seg) {
        return nullptr;
    }
    while ((seg = seg->prev1(engrave::score::SegmentType::CHORD_REST))) {
        const track_idx_t strack = lyrics->staff_idx() * ::engrave::score::voices;
        const track_idx_t etrack = strack + ::engrave::score::voices;
        for (track_idx_t track = strack; track < etrack; ++track) {
            EngravingItem *el = seg->element(track);
            Lyrics *prev_lyrics = el && el->is_chord() ? to_chord_rest(el)->lyrics(lyrics->verse(), lyrics->placement()) : nullptr;
            if (prev_lyrics) {
                return prev_lyrics;
            }
        }
    }
    return nullptr;
}

Lyrics *Navigation::next_lyrics(const Lyrics *lyrics) {
    Segment *seg = lyrics->ownership_parent() ? lyrics->segment() : nullptr;
    if (!seg) {
        return nullptr;
    }
    Segment *next_segment = seg;
    while ((next_segment = next_segment->next1(engrave::score::SegmentType::CHORD_REST))) {
        const track_idx_t strack = lyrics->staff_idx() * ::engrave::score::voices;
        const track_idx_t etrack = strack + ::engrave::score::voices;
        for (track_idx_t track = strack; track < etrack; ++track) {
            EngravingItem *el = next_segment->element(track);
            Lyrics *next_lyrics = el && el->is_chord() ? to_chord_rest(el)->lyrics(lyrics->verse(), lyrics->placement()) : nullptr;
            if (next_lyrics) {
                return next_lyrics;
            }
        }
    }
    return nullptr;
}
} // namespace engrave::score
