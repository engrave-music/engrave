// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <loia/array.h>
#include <loia/fn.h>
#include <loia/optional.h>
#include <loia/string.h>

//! The score walk sends rendered events and playback context to a Store:
//!
//!   bool contains(const InstrumentTrackId &) const;           // the track already exists
//!   void touch(const InstrumentTrackId &);                    // creates the track
//!   void resolve_setup(const InstrumentTrackId &, Resolve);   // creates the track, resolve(PlaybackSetupData &)
//!   const PlaybackSetupData *find_setup(const InstrumentTrackId &) const;
//!   void apply_context(const InstrumentTrackId &, PlaybackPartData &, Walk &, bool last_track); // dynamics and context events
//!   void emit(const InstrumentTrackId &, Render);             // creates the track, render(track, progress)

#include <loia/flat_set.h>
#include <loia/utility.h>

#include "../dom/fret.h"
#include "../dom/harmony.h"
#include "../dom/masterscore.h"
#include "../dom/measure.h"
#include "../dom/measurerepeat.h"
#include "../dom/part.h"
#include "../dom/repeatlist.h"
#include "../dom/segment.h"
#include "../dom/staff.h"
#include "../types/types.h"
#include "global/checkedbuf.h"
#include "log.h"
#include "mpe/articulationprofilebundle.h"
#include "mpe/events.h"
#include "playbackcontext.h"
#include "playbackeventsrenderer.h"
#include "playbackrelease.h"
#include "playbacksetupdataresolver.h"

namespace mu::engraving {
//! The metronome track, present in every walk
inline const InstrumentTrackId &playback_metronome_track_id() {
    static const InstrumentTrackId id{999, loia::String("metronome")};
    return id;
}

inline InstrumentTrackId playback_chord_symbols_track_id(const ID &part_id) { return {part_id, loia::String("chord_symbols")}; }

inline bool is_playback_chord_symbols_track(const InstrumentTrackId &track_id) {
    return track_id == playback_chord_symbols_track_id(track_id.part_id);
}

//! One part's context, applied to each of the part's tracks
struct PlaybackPartData {
    inline explicit PlaybackPartData(loia::Optional<loia::FnRef<bool()>> checkpoint = loia::nullopt) : checkpoint_(checkpoint) {}

    template <class F>
        requires(!loia::is_lvalue_reference_v<F> && !loia::SameAs<loia::remove_cvref_t<F>, loia::Optional<loia::FnRef<bool()>>> &&
                 !loia::SameAs<loia::remove_cvref_t<F>, loia::FnRef<bool()>> && !loia::SameAs<loia::remove_cvref_t<F>, loia::NullOptT>)
    explicit PlaybackPartData(F &&) = delete;

    PlaybackPartData(const PlaybackPartData &) = delete;
    PlaybackPartData &operator=(const PlaybackPartData &) = delete;

    inline ~PlaybackPartData() { loia::ignore = release(); }

    inline bool release() {
        if (sound_presets.empty() && text_articulations.empty() && syllables.empty()) return true;
        return release_playback_polled(checkpoint_, [&](const auto &step) {
            drain_playback_back(sound_presets, step);
            drain_playback_back(text_articulations, step);
            drain_playback_back(syllables, step);
        });
    }

    loia::Optional<loia::FnRef<bool()>> checkpoint_ = loia::nullopt;
    muse::mpe::DynamicAutomationLayers dynamics;
    loia::FlatMap<muse::mpe::timestamp_t, muse::mpe::SoundPresetChangeEventList> sound_presets;
    loia::FlatMap<muse::mpe::timestamp_t, muse::mpe::TextArticulationEventList> text_articulations;
    loia::FlatMap<muse::mpe::timestamp_t, muse::mpe::SyllableEventList> syllables;
};

template <class Store, class Profiles = muse::mpe::ArticulationProfileBundle>
struct PlaybackWalk {
    using ChangedTrackIdSet = InstrumentTrackIdSet;

    Score *score = nullptr;
    const PlaybackContextPtr &playback_ctx;
    const PlaybackEventsRenderer &renderer;
    const PlaybackSetupDataResolver &setup_resolver;
    const Profiles *profiles_repository = nullptr;
    loia::Optional<loia::FnRef<bool()>> checkpoint_callback = loia::nullopt;
    bool expand_repeats = true;
    bool metronome_enabled = true;
    Store &store;
    mutable bool cancelled = false;
    loia::Optional<muse::StoreLimit> limit_error;

    bool checkpoint() const {
        if (cancelled || limit_error.has_value() || store.stopped()) {
            return true;
        }
        if (checkpoint_callback && (*checkpoint_callback)()) {
            cancelled = true;
            return true;
        }
        return false;
    }

    bool update(const int tick_from, const int tick_to, const track_idx_t track_from, const track_idx_t track_to,
                ChangedTrackIdSet *track_changes = nullptr) {
        score->master_score()->set_expand_repeats(expand_repeats);
        if (!update_setup_data()) return false;
        if (!update_context(track_from, track_to, tick_from, tick_to)) return false;
        return update_events(tick_from, tick_to, track_from, track_to, track_changes);
    }

    const RepeatList &repeat_list() const {
        score->master_score()->set_expand_repeats(expand_repeats);

        return score->repeat_list();
    }

    muse::mpe::ArticulationsProfilePtr default_articulation_profile(const InstrumentTrackId &track_id) const {
        const muse::mpe::PlaybackSetupData *setup_data = store.find_setup(track_id);
        if (!setup_data) {
            return loia::nullopt;
        }

        if (!profiles_repository) {
            return loia::nullopt;
        }

        return profiles_repository->default_profile(setup_data->category);
    }

    bool update_setup_data() {
        EID score_eid = score->eid();
        if (!score_eid.is_valid()) {
            score_eid = score->assign_new_eid();
        }

        loia::Array<char, EID::max_str_size> score_id_buf{};
        const char *score_id_end = score_eid.to_chars(score_id_buf.data(), score_id_buf.data() + score_id_buf.size());
        loia::String score_id(score_id_buf.data(), static_cast<loia::usize>(score_id_end - score_id_buf.data()));

        for (const Part *part : score->parts()) {
            if (checkpoint()) return false;
            for (const auto &pair : part->instruments()) {
                if (checkpoint()) return false;
                InstrumentTrackId track_id{part->id(), pair.second->id()};
                if (!track_id.is_valid() || store.contains(track_id)) {
                    continue;
                }

                store.resolve_setup(track_id, [&](muse::mpe::PlaybackSetupData &setup_data) {
                    setup_resolver.resolve_setup_data(pair.second, setup_data);
                    setup_data.score_id = score_id;
                });
                if (store.stopped()) return false;
            }

            if (part->has_chord_symbol()) {
                InstrumentTrackId track_id = playback_chord_symbols_track_id(part->id());
                store.resolve_setup(track_id, [&](muse::mpe::PlaybackSetupData &setup_data) {
                    setup_resolver.resolve_chord_symbols_setup_data(part->instrument(), setup_data);
                    setup_data.score_id = score_id;
                });
                if (store.stopped()) return false;
            }
        }

        store.resolve_setup(playback_metronome_track_id(), [&](muse::mpe::PlaybackSetupData &setup_data) {
            setup_resolver.resolve_metronome_setup_data(setup_data);
            setup_data.score_id = score_id;
        });
        return !store.stopped();
    }

    bool update_context(const track_idx_t track_from, const track_idx_t track_to, const int tick_from, const int tick_to) {
        const auto poll = [this] { return checkpoint(); };
        const loia::FnRef<bool()> poll_ref(poll);
        const auto updated = (*playback_ctx)->update(track_from, track_to, tick_from, tick_to, expand_repeats, poll_ref);
        if (!updated.has_value()) {
            limit_error = updated.error();
            return false;
        }
        if (!*updated || checkpoint()) return false;

        for (const Part *part : score->parts()) {
            if (checkpoint()) return false;
            const TrackRange track_range = part->track_range();
            if (track_to <= track_range.start_track || track_from >= track_range.end_track) {
                continue;
            }

            InstrumentTrackIdSet track_ids = part->instrument_track_id_set();
            if (part->has_chord_symbol()) {
                track_ids.insert(playback_chord_symbols_track_id(part->id()));
            }

            if (track_ids.empty()) {
                continue;
            }

            PlaybackPartData data(poll_ref);
            data.dynamics = (*playback_ctx)->dynamic_level_layers(track_range.start_track, track_range.end_track, poll_ref);
            if (checkpoint()) return false;
            data.sound_presets = (*playback_ctx)->sound_presets(track_range.start_track, track_range.end_track, poll_ref);
            if (checkpoint()) return false;
            data.text_articulations = (*playback_ctx)->text_articulations(track_range.start_track, track_range.end_track, poll_ref);
            if (checkpoint()) return false;
            data.syllables = (*playback_ctx)->syllables(track_range.start_track, track_range.end_track, poll_ref);
            if (checkpoint()) return false;

            for (auto it = track_ids.cbegin(); it != track_ids.cend(); ++it) {
                if (checkpoint()) return false;
                auto next_it = it;
                ++next_it;
                store.apply_context(*it, data, *this, next_it == track_ids.cend());
                if (checkpoint()) return false;
            }
            if (!data.release()) {
                cancelled = true;
                return false;
            }
        }
        return true;
    }

    bool process_segment(const int tick_position_offset, const Segment *segment, const loia::FlatSet<staff_idx_t> &staff_idx_set,
                         bool is_first_chord_rest_segment_of_measure, ChangedTrackIdSet *track_changes) {
        for (const EngravingItem *item : segment->annotations()) {
            if (checkpoint()) return false;
            if (!item || !item->part()) {
                continue;
            }

            const Harmony *chord_symbol = find_chord_symbol(item);
            if (!chord_symbol) {
                continue;
            }

            staff_idx_t staff_idx = item->staff_idx();
            if (staff_idx_set.find(staff_idx) == staff_idx_set.cend()) {
                continue;
            }

            InstrumentTrackId track_id = playback_chord_symbols_track_id(item->part()->id());

            muse::mpe::ArticulationsProfilePtr profile = default_articulation_profile(track_id);
            if (!profile) {
                LOGE() << "unsupported instrument family: " << item->part()->id();
                continue;
            }

            if (chord_symbol->play()) {
                store.emit(track_id, [&](auto &track, auto &progress) {
                    renderer.render_chord_symbol(chord_symbol, tick_position_offset, profile, playback_ctx, track, progress);
                });
                if (store.stopped()) return false;
            }

            collect_changes_tracks(track_id, track_changes);
        }

        if (segment->is_time_tick_type()) {
            return true; // optimization: search only for annotations
        }

        for (const EngravingItem *item : segment->elist()) {
            if (checkpoint()) return false;
            if (!item || !item->is_chord_rest() || !item->part()) {
                continue;
            }

            staff_idx_t staff_idx = item->staff_idx();
            if (staff_idx_set.find(staff_idx) == staff_idx_set.cend()) {
                continue;
            }

            InstrumentTrackId track_id = id_key(item);

            if (!track_id.is_valid()) {
                continue;
            }

            if (is_first_chord_rest_segment_of_measure) {
                if (item->is_measure_repeat()) {
                    const MeasureRepeat *measure_repeat = to_measure_repeat(item);
                    const Measure *current_measure = measure_repeat->measure();

                    if (!process_measure_repeat(tick_position_offset, measure_repeat, current_measure, staff_idx, track_changes)) {
                        return false;
                    }

                    continue;
                } else if (item->voice() == 0) {
                    const Measure *current_measure = segment->measure();

                    if (current_measure->measure_repeat_count(staff_idx) > 0) {
                        const MeasureRepeat *measure_repeat = current_measure->measure_repeat_element(staff_idx);

                        if (!process_measure_repeat(tick_position_offset, measure_repeat, current_measure, staff_idx, track_changes)) {
                            return false;
                        }
                        continue;
                    }
                }
            }

            if (item->is_rest_family()) {
                continue;
            }

            muse::mpe::ArticulationsProfilePtr profile = default_articulation_profile(track_id);
            if (!profile) {
                LOGE() << "unsupported instrument family: " << item->part()->id();
                continue;
            }

            store.emit(track_id, [&](auto &track, auto &progress) {
                renderer.render(item, tick_position_offset, profile, playback_ctx, track, progress);
            });
            if (store.stopped()) return false;

            collect_changes_tracks(track_id, track_changes);
        }
        return true;
    }

    bool process_measure_repeat(const int tick_position_offset, const MeasureRepeat *measure_repeat, const Measure *current_measure,
                                const staff_idx_t staff_idx, ChangedTrackIdSet *track_changes) {
        if (!measure_repeat || !current_measure) {
            return true;
        }

        const Measure *referring_measure = measure_repeat->referring_measure(current_measure);
        if (!referring_measure) {
            return true;
        }

        IF_ASSERT_FAILED(referring_measure != current_measure) { return true; }

        int current_measure_tick = current_measure->tick().ticks();
        int referring_measure_tick = referring_measure->tick().ticks();
        int repeat_position_tick_offset = current_measure_tick - referring_measure_tick;
        int tick_from = tick_position_offset + repeat_position_tick_offset;

        loia::FlatSet<staff_idx_t> staff_to_process_idx_set;
        staff_to_process_idx_set.insert(staff_idx);
        int chord_rest_segment_num = -1;

        for (const Segment *seg = referring_measure->first(); seg; seg = seg->next()) {
            if (checkpoint()) return false;
            if (!seg->is_chord_rest_type() && !seg->is_time_tick_type()) {
                continue;
            }

            if (seg->is_chord_rest_type()) {
                chord_rest_segment_num++;
            }

            if (!process_segment(tick_from, seg, staff_to_process_idx_set, chord_rest_segment_num == 0, track_changes)) {
                return false;
            }
        }
        return true;
    }

    bool update_events(const int tick_from, const int tick_to, const track_idx_t track_from, const track_idx_t track_to,
                       ChangedTrackIdSet *track_changes = nullptr) {

        const auto dom_staves = score->staff_idx_set_from_range(track_from, track_to, [](const Staff &staff) {
            return staff.is_primary_staff(); // skip linked staves
        });
        if (const auto grown = muse::try_checked_grow<staff_idx_t>(0, dom_staves.size()); !grown) {
            limit_error = grown.error();
            return false;
        }
        loia::FlatSet<staff_idx_t> staff_to_process_idx_set(dom_staves.begin(), dom_staves.end());

        const muse::mpe::ArticulationsProfilePtr metronome_profile = default_articulation_profile(playback_metronome_track_id());
        // Keep an empty metronome track even when metronome rendering is disabled.
        store.touch(playback_metronome_track_id());
        if (store.stopped()) return false;

        for (const RepeatSegment *repeat_segment : repeat_list()) {
            if (checkpoint()) return false;
            int tick_position_offset = repeat_segment->utick - repeat_segment->tick;
            int repeat_start_tick = repeat_segment->tick;
            int repeat_end_tick = repeat_segment->end_tick();

            if (repeat_start_tick > tick_to || repeat_end_tick <= tick_from) {
                continue;
            }

            for (const Measure *measure : repeat_segment->measure_list()) {
                if (checkpoint()) return false;
                int measure_start_tick = measure->tick().ticks();
                int measure_end_tick = measure->end_tick().ticks();

                if (measure_start_tick > tick_to || measure_end_tick <= tick_from) {
                    continue;
                }

                int chord_rest_segment_num = -1;

                for (const Segment *segment = measure->first(); segment; segment = segment->next()) {
                    if (checkpoint()) return false;
                    if (!segment->is_chord_rest_type() && !segment->is_time_tick_type()) {
                        continue;
                    }

                    int segment_start_tick = segment->tick().ticks();
                    // Segment::ticks() is a spacing interval produced from visible
                    // layout shapes. Bound this source event group by the next
                    // musical segment instead, including the first unplaced chord.
                    int segment_end_tick = measure_end_tick;
                    for (const Segment *next = segment->next(); next; next = next->next()) {
                        if (!next->is_chord_rest_type() && !next->is_time_tick_type()) continue;
                        const int next_tick = next->tick().ticks();
                        if (next_tick > segment_start_tick) {
                            segment_end_tick = next_tick;
                            break;
                        }
                    }

                    if (segment_start_tick > tick_to || segment_end_tick <= tick_from) {
                        continue;
                    }

                    if (segment->is_chord_rest_type()) {
                        chord_rest_segment_num++;
                    }

                    if (!process_segment(tick_position_offset, segment, staff_to_process_idx_set, chord_rest_segment_num == 0,
                                         track_changes)) {
                        return false;
                    }
                }

                if (metronome_enabled) {
                    store.emit(playback_metronome_track_id(), [&](auto &track, auto &progress) {
                        renderer.render_metronome(score, measure, tick_position_offset, metronome_profile, track, progress);
                    });
                    if (store.stopped()) return false;
                    collect_changes_tracks(playback_metronome_track_id(), track_changes);
                }
            }
        }
        return true;
    }

    InstrumentTrackId id_key(const EngravingItem *item) const {
        if (item->is_harmony()) {
            return playback_chord_symbols_track_id(item->part()->id());
        }

        return make_instrument_track_id(item);
    }

    static const Harmony *find_chord_symbol(const EngravingItem *item) {
        if (item->is_harmony()) {
            return to_harmony(item);
        } else if (item->is_fret_diagram()) {
            return to_fret_diagram(item)->harmony();
        }

        return nullptr;
    }

    static void collect_changes_tracks(const InstrumentTrackId &track_id, ChangedTrackIdSet *result) {
        if (!result) {
            return;
        }

        result->insert(track_id);
    }
};
} // namespace mu::engraving
