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
#pragma once

#include <loia/fn.h>
#include <loia/hash_map.h>
#include <loia/optional.h>
#include <loia/span.h>
#include <loia/string.h>
#include <loia/vec.h>

#include "dom/sharedpart.h"
#include "dom/stavesharinglabel.h"
#include "layoutcontext.h"

namespace mu::engraving {
struct InstrumentChange;
} // namespace mu::engraving

namespace mu::engraving::rendering::score {
struct StaveSharingLayout {
    static bool update_stave_sharing_for_full_system(MeasureBase *first_mb, MeasureBase *last_mb, LayoutContext &ctx,
                                                     bool display_measures);
    static void relayout_measures_on_track_map_changed(System *system, LayoutContext &ctx);
    static bool update_stave_sharing_for_last_added_measure(System *system, LayoutContext &ctx);
    static void update_notation_without_recomputing_track_map(Measure *measure, LayoutContext &ctx);

private:
    using TrackGroup = loia::Vec<track_idx_t>;

    struct StaveSharingContext {
        bool update_for_last_added = true;
        bool track_map_changed = false;
        Fraction s_tick = Fraction(0, 1);
        Fraction e_tick = Fraction(0, 1);
        loia::Vec<Segment *> all_segments;
        loia::Vec<Segment *> cr_segments;
        loia::Vec<Segment *> segments_to_update;
        loia::Vec<Segment *> cr_segments_to_update;
        loia::Vec<Spanner *> overlapping_spanners;

        SharedPart *cur_shared_part = nullptr;
        loia::HashSet<Note *> shared_unison_notes;
        loia::Vec<StaveSharingLabel *> old_stave_sharing_labels;
        loia::Vec<StaveSharingLabel *> updated_stave_sharing_labels;

        Score *score = nullptr;
        LayoutContext &layout_ctx;
        const MStyle &style;

        StaveSharingContext(MeasureBase *first, MeasureBase *last, LayoutContext &ctx, bool display_measures = false);
        loia::Span<Segment *const> segments_in_range(loia::Span<Segment *const> segments) const;
        const SharedTrackMap &map_at_tick(const Fraction &tick) const;
        void collect_overlapping_spanners();
    };

    static void update_stave_sharing(StaveSharingContext &ctx);

    static void update_track_maps(StaveSharingContext &ctx);
    static TrackGroup participating_tracks(const StaveSharingContext &ctx);
    static bool is_valid(const SharedTrackMap &map, const TrackGroup &origin_tracks, StaveSharingContext &ctx);
    static loia::Optional<SharedTrackMap> compute_track_map(const TrackGroup &origin_tracks, StaveSharingContext &ctx);

    static bool same_instrument(track_idx_t prev_track, track_idx_t next_track, const Fraction &tick, StaveSharingContext &ctx);
    static bool same_jianpu_numbering(track_idx_t prev_track, track_idx_t next_track, const Fraction &tick, const StaveSharingContext &ctx,
                                      const Staff *destination = nullptr);

    static bool is_unison(track_idx_t prev_track, track_idx_t next_track, StaveSharingContext &ctx);
    static bool can_go_to_same_voice(track_idx_t prev_track, track_idx_t next_track, StaveSharingContext &ctx,
                                     const TrackGroup &cur_track_group, loia::HashSet<Note *> &local_unison_notes,
                                     const Staff *destination = nullptr);

    static bool check_segment_for_same_voice(Segment *segment, track_idx_t prev_track, track_idx_t next_track);
    static bool check_clef_key_time_sig_for_same_voice(Segment *segment, track_idx_t prev_track, track_idx_t next_track);
    static bool seg_has_local_key_sig(const Segment *segment, const SharedPart *shared_part);
    static bool check_segment_annotations_for_same_voice(Segment *segment, track_idx_t prev_track, track_idx_t next_track);
    static bool check_items_for_same_voice(Segment *segment, track_idx_t prev_track, track_idx_t next_track,
                                           loia::FnRef<bool(const EngravingItem *, const EngravingItem *)> is_equal);
    static bool check_note_spanners_for_unison(const Note *note1, const Note *note2, const StaveSharingContext &ctx);
    static bool check_spanners_for_same_voice(track_idx_t prev_track, track_idx_t next_track, StaveSharingContext &ctx);
    static bool check_articulations_for_same_voice(Chord *chord1, Chord *chord2);

    static bool can_go_to_same_stave(track_idx_t prev_track, track_idx_t next_track, bool allow_voice_crossing, StaveSharingContext &ctx);

    static void update_notation(StaveSharingContext &ctx);
    static void compute_segments_to_update(StaveSharingContext &ctx);
    static void disconnect_all(StaveSharingContext &ctx);

    static EngravingItem *make_shared_item(EngravingItem *origin_item, EngravingItem *possible_shared_item, track_idx_t shared_track,
                                           EngravingObject *shared_parent,
                                           loia::FnRef<bool(const EngravingItem *, const EngravingItem *)> is_equal);

    static void make_shared_notation(StaveSharingContext &ctx);
    static void make_shared_clef_key_time_sigs(StaveSharingContext &ctx);
    static void make_shared_chord_rests(StaveSharingContext &ctx);
    static void make_shared_breaths(StaveSharingContext &ctx);
    static void make_shared_articulations(Chord *origin_chord, Chord *shared_chord);
    static void make_shared_ties_and_note_spanners(Note *origin_note, Note *shared_note);
    static void make_shared_annotations(StaveSharingContext &ctx);
    static void make_shared_spanners(StaveSharingContext &ctx);

    static void make_stave_sharing_labels(StaveSharingContext &ctx);
    static bool unison_note_needs_label(Note *unison_note, bool &is_for_new_system, StaveSharingContext &ctx);
    static loia::String format_unison_label(Note *unison_note, const SharedTrackMap &track_map, bool is_for_new_system,
                                            const StaveSharingContext &ctx);
    static loia::String format_instrument_change_lable(const InstrumentChange *origin_change, const InstrumentChange *shared_change,
                                                       const StaveSharingContext &ctx);

    static void manage_voice_property_and_track_for_shared_items(loia::Span<EngravingItem *const> shared_items,
                                                                 track_idx_t start_origin_track, track_idx_t end_origin_track,
                                                                 const SharedTrackMap &track_map);

    static void cleanup(StaveSharingContext &ctx);
    static void fill_rests_if_need(StaveSharingContext &ctx);
    static void add_measure_rests_if_need(StaveSharingContext &ctx);
};
} // namespace mu::engraving::rendering::score
