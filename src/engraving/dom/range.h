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

#include <loia/hash_map.h>
#include <loia/optional.h>
#include <loia/vec.h>

#include "../infrastructure/sourcehandle.h"
#include "../types/fraction.h"
#include "../types/types.h"

namespace mu::engraving {
struct EngravingItem;
struct Measure;
struct Tuplet;
struct Segment;
enum class SegmentType;
struct Spanner;
struct ScoreRange;
struct ChordRest;
struct Chord;
struct Note;
struct Score;
struct Tie;
struct BarLine;
struct Spacer;
struct Marker;
struct Volta;

//---------------------------------------------------------
//   TrackList
//---------------------------------------------------------

struct TrackList : loia::Vec<EngravingItem *> {

public:
    struct WrittenChordSpan {
        Chord *first = nullptr;
        Chord *last = nullptr;
    };

    using WrittenChordMap = loia::HashMap<const Chord *, WrittenChordSpan>;

    inline TrackList(ScoreRange *r) { range_ = r; }

    ~TrackList();

    inline Fraction ticks() const { return duration_; }

    inline ScoreRange *range() const { return range_; }

    inline track_idx_t track() const { return track_; }

    inline void set_track(track_idx_t val) { track_ = val; }

    void read(const Segment *fs, const Segment *ls);
    bool write(Score *, const Fraction &, WrittenChordMap *written_chords = nullptr) const;

    void append_gap(const Fraction &, Score *score);
    bool truncate(const Fraction &);
    void dump() const;

private:

    Tuplet *write_tuplet(Tuplet *parent, Tuplet *tuplet, Measure *&measure, Fraction &rest,
                         WrittenChordMap *written_chords = nullptr) const;
    void append(EngravingItem *);
    void append_tuplet(Tuplet *src_tuplet, Tuplet *dst_tuplet);
    void combine_tuplet(Tuplet *dst, Tuplet *src);

    Fraction duration_;
    ScoreRange *range_ = nullptr;
    track_idx_t track_ = 0;
};

//---------------------------------------------------------
//   Annotation
//---------------------------------------------------------

struct Annotation {
    Fraction tick;
    SegmentType seg_type{};
    EngravingItem *e = nullptr;
};

//---------------------------------------------------------
//   ScoreRange
//---------------------------------------------------------

struct ScoreRange {
    inline ScoreRange() {}

    ~ScoreRange();
    void read(Segment *first, Segment *last, bool read_spanner = true);
    bool write(Score *, const Fraction &) const;
    Fraction ticks() const;

    inline Segment *first() const { return first_; }

    inline Segment *last() const { return last_; }

    void fill(const Fraction &);
    bool truncate(const Fraction &);

protected:
    loia::Vec<Spanner *> spanner_;
    mutable loia::Vec<Annotation> annotations_;

private:
    struct BarLinesBackup {
        Fraction s_position;
        bool former_measure_start_or_end;
        BarLine *bl = nullptr;
    };

    loia::Vec<BarLinesBackup> bar_lines_;

    void backup_bar_lines(Segment *first, Segment *last);
    bool insert_bar_line(Measure *m, const BarLinesBackup &bar_line) const;
    void restore_bar_lines(Score *score, const Fraction &tick) const;
    void delete_bar_lines();

    struct BreaksBackup {
        Fraction s_position;
        LayoutBreakType l_break_type;
    };

    loia::Vec<BreaksBackup> breaks_;

    void backup_breaks(Segment *first, Segment *last);
    void restore_breaks(Score *score, const Fraction &tick) const;

    struct StartEndRepeatBackup {
        Fraction s_position;
        bool is_start_repeat;
    };

    loia::Vec<StartEndRepeatBackup> start_end_repeats_;

    void backup_repeats(Segment *first, Segment *last);
    void restore_repeats(Score *score, const Fraction &tick) const;

    struct SpacerBackup {
        Fraction s_position;
        staff_idx_t staff_idx;
        Spacer *s = nullptr;
    };

    void backup_spacers(Segment *first, Segment *last);
    void restore_spacers(Score *score, const Fraction &tick) const;
    void delete_spacers();

    struct JumpsMarkersBackup {
        Fraction s_position;
        EngravingItem *e = nullptr;
    };

    bool end_of_measure_element(EngravingItem *e) const;
    void backup_jumps_and_markers(Segment *first, Segment *last);
    void restore_jumps_and_markers(Score *score, const Fraction &tick) const;
    void delete_jumps_and_markers();

    void restore_volta(Score *score, const Fraction &tick, Volta *v) const;

    struct NoteEndpointRef {
        const Chord *range_chord = nullptr;
        SourceHandle staff;
        bool is_grace = false;
        bool is_after_grace = false;
        loia::usize grace_index = 0;
        int pitch = 0;
        int string = 0;
        int tpc1 = 0;
        int tpc2 = 0;
        loia::usize note_ordinal = 0;
        loia::Optional<loia::usize> local_grace;

        bool matches(const Note &note) const;
        SourceHandle external_note;
    };

    struct NoteSpannerCopy {
        Spanner *spanner = nullptr;
        NoteEndpointRef start;
        NoteEndpointRef end;
        bool single_note = false;
    };

    struct NoteSpannerBackup {
        loia::Vec<NoteSpannerCopy> copies;
    };

    struct LocalGraceBackup {
        const Chord *source = nullptr;
        const Chord *range_chord = nullptr;
        SourceHandle staff;
        Chord *grace = nullptr;
        loia::usize split_grace_index = 0;
    };

    struct LocalGraceTieBackup {
        Tie *tie = nullptr;
        NoteEndpointRef start;
        NoteEndpointRef end;
    };

    void record_read_chord(const Chord *src, const Chord *dst);
    bool can_absorb_continuation(const Chord *range_chord, const Chord *continuation) const;
    loia::usize backup_local_grace(const Chord &chord, const Chord *range_chord, SourceHandle staff);
    bool make_note_endpoint_ref(Note *note, NoteEndpointRef &out);
    void backup_note_spanners(const Fraction &stick, const Fraction &etick);
    void restore_note_spanners(Score *score, const TrackList::WrittenChordMap &written_chords) const;
    void delete_note_spanners();

    friend struct TrackList;

    loia::Vec<TrackList *> tracks_;
    mutable loia::Vec<Tie *> start_ties_;
    loia::Vec<SpacerBackup> spacers_;
    loia::Vec<JumpsMarkersBackup> jumps_markers_;
    loia::HashMap<const Chord *, const Chord *> read_chords_;
    loia::HashSet<const Chord *> continuation_boundaries_;
    loia::Vec<NoteSpannerBackup> note_spanners_;
    loia::Vec<LocalGraceBackup> local_graces_;
    loia::Vec<LocalGraceTieBackup> local_grace_ties_;
    Segment *first_ = nullptr;
    Segment *last_ = nullptr;
};
} // namespace mu::engraving
