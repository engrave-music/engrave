module;
#include "engrave/base/macros/global.h"

module engrave.engraving.playback;

import loia;
import muse.global;
import muse.draw;
import muse.mpe;
import engrave.engraving.types;
import engrave.engraving.dom;
import :mapping;

// SPDX-License-Identifier: GPL-3.0-only

namespace engrave::score {
namespace {
template <class Store, class Profiles = engrave::base::mpe::ArticulationProfileBundle>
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
    loia::Optional<engrave::base::StoreLimit> limit_error;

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

    engrave::base::mpe::ArticulationsProfilePtr default_articulation_profile(const InstrumentTrackId &track_id) const {
        const engrave::base::mpe::PlaybackSetupData *setup_data = store.find_setup(track_id);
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
                if (!track_id.is_valid() || !store.selected(track_id) || store.contains(track_id)) {
                    continue;
                }

                store.resolve_setup(track_id, [&](engrave::base::mpe::PlaybackSetupData &setup_data) {
                    setup_resolver.resolve_setup_data(pair.second, setup_data);
                    setup_data.score_id = score_id;
                });
                if (store.stopped()) return false;
            }

            const auto chords = playback_chord_symbols_track_id(part->id());
            if (store.selected(chords) && part->has_chord_symbol()) {
                store.resolve_setup(chords, [&](engrave::base::mpe::PlaybackSetupData &setup_data) {
                    setup_resolver.resolve_chord_symbols_setup_data(part->instrument(), setup_data);
                    setup_data.score_id = score_id;
                });
                if (store.stopped()) return false;
            }
        }

        store.resolve_setup(playback_metronome_track_id(), [&](engrave::base::mpe::PlaybackSetupData &setup_data) {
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

            // The shared context above must see every staff. Only extract and freeze layers
            // for tracks that will consume them, including individual instrument changes.
            InstrumentTrackIdSet track_ids = part->instrument_track_id_set();
            track_ids.erase_if([&](const auto &id) { return !store.selected(id); });
            const auto chords = playback_chord_symbols_track_id(part->id());
            if (store.selected(chords) && part->has_chord_symbol()) track_ids.insert(chords);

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

            const auto track_id = playback_chord_symbols_track_id(item->part()->id());
            if (!store.selected(track_id)) continue;

            engrave::base::mpe::ArticulationsProfilePtr profile = default_articulation_profile(track_id);
            if (!profile) {
                LOGE() << "unsupported instrument family: " << item->part()->id().to_uint64();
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

            // A repeat placeholder can use another instrument. Select the referenced
            // event at its source tick, after walking the repeat with its time offset.
            if (item->is_rest_family() || !store.selected(track_id)) continue;

            engrave::base::mpe::ArticulationsProfilePtr profile = default_articulation_profile(track_id);
            if (!profile) {
                LOGE() << "unsupported instrument family: " << item->part()->id().to_uint64();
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
        if (const auto grown = engrave::base::try_checked_grow<staff_idx_t>(0, dom_staves.size()); !grown) {
            limit_error = grown.error();
            return false;
        }
        loia::FlatSet<staff_idx_t> staff_to_process_idx_set(dom_staves.begin(), dom_staves.end());

        const engrave::base::mpe::ArticulationsProfilePtr metronome_profile = default_articulation_profile(playback_metronome_track_id());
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

                if (metronome_enabled && store.selected(playback_metronome_track_id())) {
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

bool track_less(const loia::Pair<InstrumentTrackId, engrave::base::mpe::TrackEvents> &entry, const InstrumentTrackId &id) noexcept {
    return entry.first < id;
}

struct FlatStore {
    PlaybackScore &score;
    const loia::Optional<PlaybackScope> &scope;
    engrave::base::mpe::FreezeProgress progress;
    loia::Optional<loia::FnRef<bool()>> on_grow = loia::nullopt;
    bool budget_stopped = false;

    bool stopped() const noexcept { return budget_stopped || progress.stopped(); }

    void check_grow() {
        if (!stopped() && on_grow && !(*on_grow)()) {
            budget_stopped = true;
        }
    }

    bool selected(const InstrumentTrackId &id) const { return !scope || scope->contains(id); }

    bool contains(const InstrumentTrackId &track_id) const { return score.find(track_id) != nullptr; }

    void touch(const InstrumentTrackId &track_id) {
        if (stopped()) return;
        loia::ignore = score.track(track_id);
        check_grow();
    }

    template <class Resolve>
    void resolve_setup(const InstrumentTrackId &track_id, Resolve &&resolve) {
        if (stopped()) return;
        resolve(score.track(track_id).setup);
        check_grow();
    }

    const engrave::base::mpe::PlaybackSetupData *find_setup(const InstrumentTrackId &track_id) const {
        const engrave::base::mpe::TrackEvents *track = score.find(track_id);
        return track ? &track->setup : nullptr;
    }

    template <class Walk>
    void apply_context(const InstrumentTrackId &track_id, const PlaybackPartData &data, const Walk &walk, bool) {
        if (stopped() || !selected(track_id)) return;
        engrave::base::mpe::TrackEvents &track = score.track(track_id);
        engrave::base::mpe::freeze_dynamics(track, data.dynamics, progress);
        check_grow();
        if (stopped()) return;

        const auto append_events = [&](const auto &events) {
            for (const auto &pair : events) {
                if (walk.checkpoint() || stopped()) return;
                engrave::base::mpe::freeze_cold_events(track, pair.first, loia::Span{pair.second}, progress);
                check_grow();
                if (stopped()) return;
            }
        };

        append_events(data.sound_presets);
        if (stopped()) return;
        append_events(data.text_articulations);
        if (stopped()) return;
        append_events(data.syllables);
    }

    template <class Render>
    void emit(const InstrumentTrackId &track_id, Render &&render) {
        if (stopped() || !selected(track_id)) return;
        ++score.renderer_calls;
        render(score.track(track_id), progress);
        check_grow();
    }
};

loia::u64 track_working_bytes(const engrave::base::mpe::TrackEvents &track) {
    return static_cast<loia::u64>(track.notes.capacity()) * sizeof(engrave::base::mpe::NoteRecord) +
           static_cast<loia::u64>(track.articulations.capacity()) * sizeof(engrave::base::mpe::ArticulationRecord) +
           static_cast<loia::u64>(track.curve_points.capacity()) * sizeof(engrave::base::mpe::CurvePoint) +
           static_cast<loia::u64>(track.dynamic_layers.capacity()) * sizeof(engrave::base::mpe::DynamicLayer) +
           static_cast<loia::u64>(track.dynamic_points.capacity()) * sizeof(engrave::base::mpe::DynamicPoint) +
           static_cast<loia::u64>(track.empty_groups.capacity()) * sizeof(engrave::base::mpe::EmptyGroup) +
           static_cast<loia::u64>(track.cold.capacity()) * sizeof(engrave::base::mpe::ColdEvent);
}

loia::u64 score_working_bytes(const PlaybackScore &score) {
    loia::u64 total =
        static_cast<loia::u64>(score.tracks.capacity()) * sizeof(loia::Pair<InstrumentTrackId, engrave::base::mpe::TrackEvents>);
    for (const auto &[id, events] : score.tracks) {
        total += track_working_bytes(events);
    }
    return total;
}
} // namespace

engrave::base::mpe::TrackEvents &PlaybackScore::track(const InstrumentTrackId &id) {
    auto it = loia::lower_bound(tracks.begin(), tracks.end(), id, track_less);
    if (it == tracks.end() || it->first != id) {
        it = tracks.insert(it, loia::Pair<InstrumentTrackId, engrave::base::mpe::TrackEvents>{id, engrave::base::mpe::TrackEvents{}});
    }
    return it->second;
}

const engrave::base::mpe::TrackEvents *PlaybackScore::find(const InstrumentTrackId &id) const {
    const auto it = loia::lower_bound(tracks.begin(), tracks.end(), id, track_less);
    return it == tracks.end() || it->first != id ? nullptr : &it->second;
}

bool PlaybackScore::release(loia::Optional<loia::FnRef<bool()>> checkpoint) {
    bool cancelled = false;
    loia::usize remaining = 4096;
    const auto poll = [&] {
        if (checkpoint && !cancelled && (*checkpoint)()) {
            cancelled = true;
        }
    };
    const auto step = [&] {
        if (--remaining == 0) {
            poll();
            remaining = 4096;
        }
    };
    poll();
    for (auto &[id, events] : tracks) {
        while (!events.cold.empty()) {
            events.cold.pop_back();
            step();
        }
    }
    if (context) (*context)->release(step);
    context.reset();
    tracks.clear();
    poll();
    return !cancelled;
}

loia::Expected<PlaybackScore, PlaybackBuildError> PlaybackScoreBuilder::build(Score *score, loia::Optional<loia::FnRef<bool()>> checkpoint,
                                                                              loia::Optional<loia::FnRef<bool(loia::u64)>> charge_bytes,
                                                                              const loia::Optional<PlaybackScope> &scope) const {
    PlaybackScore result;
    if (!score) return result;

    loia::u64 charged_bytes = 0;
    bool cancelled = false;
    bool budget_exceeded = false;
    const auto charge_growth = [&]() -> bool {
        if (budget_exceeded) return false;
        if (!charge_bytes) return true;
        const loia::u64 current = score_working_bytes(result);
        if (current > charged_bytes) {
            const loia::u64 delta = current - charged_bytes;
            charged_bytes = current;
            if (!(*charge_bytes)(delta)) {
                budget_exceeded = true;
                return false;
            }
        }
        return true;
    };

    if (score->measures()->empty() || !score->last_measure()) {
        // Legacy export creates this entry before the empty-score load returns.
        loia::ignore = result.track(playback_metronome_track_id());
        if (!charge_growth()) {
            loia::ignore = result.release();
            return loia::Unexpected(PlaybackBuildError{PlaybackBuildError::Kind::BudgetLimit, "playback working memory budget exceeded"});
        }
        return result;
    }

    const auto polled_checkpoint = [&]() -> bool {
        if (cancelled || budget_exceeded) return true;
        if (!charge_growth()) return true;
        if (checkpoint && (*checkpoint)()) {
            cancelled = true;
            return true;
        }
        return false;
    };
    const loia::Optional<loia::FnRef<bool()>> active_checkpoint =
        (checkpoint || charge_bytes) ? loia::Optional<loia::FnRef<bool()>>(polled_checkpoint) : checkpoint;
    const loia::Optional<loia::FnRef<bool()>> on_grow = charge_bytes ? loia::Optional<loia::FnRef<bool()>>(charge_growth) : loia::nullopt;

    FlatStore store{result, scope, {}, on_grow};
    store.progress.checkpoint = active_checkpoint;
#ifdef ENGRAVE_PLAYBACK_HARNESS
    auto dump_note_cb = [this](const engrave::base::mpe::TrackEvents &track, const engrave::base::mpe::NoteRecord &note,
                               const engrave::base::mpe::ArticulationMap &articulations) { return dump_note(track, note, articulations); };
    if (dump_note) {
        store.progress.dump_note.emplace(dump_note_cb);
    }
#endif
    if (active_checkpoint && (*active_checkpoint)()) {
        if (budget_exceeded) {
            return loia::Unexpected(PlaybackBuildError{PlaybackBuildError::Kind::BudgetLimit, "playback working memory budget exceeded"});
        }
        return loia::Unexpected(PlaybackBuildError{PlaybackBuildError::Kind::Cancelled, "playback build cancelled"});
    }

    result.context = loia::make_arc<PlaybackContext>(score);
    const PlaybackContextPtr &playback_ctx = result.context;
    const PlaybackEventsRenderer renderer;
    PlaybackSetupDataResolver setup_resolver;
    PlaybackWalk<FlatStore> walk{score,        playback_ctx,      renderer, setup_resolver, &profiles, active_checkpoint,
                                 play_repeats, metronome_enabled, store};

    struct ReleaseGuard {
        PlaybackScore &score;
        bool committed = false;

        ~ReleaseGuard() noexcept {
            if (!committed) loia::ignore = score.release();
        }
    } guard{result};

    loia::ignore = walk.update(0, score->last_measure()->end_tick().ticks(), 0, score->ntracks());
    loia::ignore = charge_growth();

    if (cancelled) {
        return loia::Unexpected(PlaybackBuildError{PlaybackBuildError::Kind::Cancelled, "playback build cancelled"});
    }
    if (budget_exceeded || store.budget_stopped) {
        return loia::Unexpected(PlaybackBuildError{PlaybackBuildError::Kind::BudgetLimit, "playback working memory budget exceeded"});
    }
    if (walk.limit_error) {
        return loia::Unexpected(PlaybackBuildError{PlaybackBuildError::Kind::StoreLimit, walk.limit_error->message});
    }
    if (store.progress.limit_error) {
        return loia::Unexpected(PlaybackBuildError{PlaybackBuildError::Kind::StoreLimit, store.progress.limit_error->message});
    }
    if (walk.cancelled || store.progress.cancelled) {
        return loia::Unexpected(PlaybackBuildError{PlaybackBuildError::Kind::Cancelled, "playback build cancelled"});
    }

    guard.committed = true;
    return result;
}
} // namespace engrave::score
