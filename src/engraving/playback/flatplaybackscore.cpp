// SPDX-License-Identifier: GPL-3.0-only
#include "flatplaybackscore.h"

#include <loia/algo.h>
#include <loia/arc.h>
#include <loia/span.h>
#include <loia/utility.h>

#include "playbackwalk.h"

namespace mu::engraving {
namespace {
bool track_less(const loia::Pair<InstrumentTrackId, muse::mpe::TrackEvents> &entry, const InstrumentTrackId &id) noexcept {
    return entry.first < id;
}

struct FlatStore {
    PlaybackScore &score;
    muse::mpe::FreezeProgress progress;
    loia::Optional<loia::FnRef<bool()>> on_grow = loia::nullopt;
    bool budget_stopped = false;

    bool stopped() const noexcept { return budget_stopped || progress.stopped(); }

    void check_grow() {
        if (!stopped() && on_grow && !(*on_grow)()) {
            budget_stopped = true;
        }
    }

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

    const muse::mpe::PlaybackSetupData *find_setup(const InstrumentTrackId &track_id) const {
        const muse::mpe::TrackEvents *track = score.find(track_id);
        return track ? &track->setup : nullptr;
    }

    template <class Walk>
    void apply_context(const InstrumentTrackId &track_id, const PlaybackPartData &data, const Walk &walk, bool) {
        if (stopped()) return;
        muse::mpe::TrackEvents &track = score.track(track_id);
        muse::mpe::freeze_dynamics(track, data.dynamics, progress);
        check_grow();
        if (stopped()) return;

        const auto append_events = [&](const auto &events) {
            for (const auto &pair : events) {
                if (walk.checkpoint() || stopped()) return;
                muse::mpe::freeze_cold_events(track, pair.first, loia::Span{pair.second}, progress);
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
        if (stopped()) return;
        render(score.track(track_id), progress);
        check_grow();
    }
};

std::uint64_t track_working_bytes(const muse::mpe::TrackEvents &track) {
    return static_cast<std::uint64_t>(track.notes.capacity()) * sizeof(muse::mpe::NoteRecord) +
           static_cast<std::uint64_t>(track.articulations.capacity()) * sizeof(muse::mpe::ArticulationRecord) +
           static_cast<std::uint64_t>(track.curve_points.capacity()) * sizeof(muse::mpe::CurvePoint) +
           static_cast<std::uint64_t>(track.dynamic_layers.capacity()) * sizeof(muse::mpe::DynamicLayer) +
           static_cast<std::uint64_t>(track.dynamic_points.capacity()) * sizeof(muse::mpe::DynamicPoint) +
           static_cast<std::uint64_t>(track.empty_groups.capacity()) * sizeof(muse::mpe::EmptyGroup) +
           static_cast<std::uint64_t>(track.cold.capacity()) * sizeof(muse::mpe::ColdEvent);
}

std::uint64_t score_working_bytes(const PlaybackScore &score) {
    std::uint64_t total =
        static_cast<std::uint64_t>(score.tracks.capacity()) * sizeof(loia::Pair<InstrumentTrackId, muse::mpe::TrackEvents>);
    for (const auto &[id, events] : score.tracks) {
        total += track_working_bytes(events);
    }
    return total;
}
} // namespace

muse::mpe::TrackEvents &PlaybackScore::track(const InstrumentTrackId &id) {
    auto it = loia::lower_bound(tracks.begin(), tracks.end(), id, track_less);
    if (it == tracks.end() || it->first != id) {
        it = tracks.insert(it, loia::Pair<InstrumentTrackId, muse::mpe::TrackEvents>{id, muse::mpe::TrackEvents{}});
    }
    return it->second;
}

const muse::mpe::TrackEvents *PlaybackScore::find(const InstrumentTrackId &id) const {
    const auto it = loia::lower_bound(tracks.begin(), tracks.end(), id, track_less);
    return it == tracks.end() || it->first != id ? nullptr : &it->second;
}

bool PlaybackScore::release(loia::Optional<loia::FnRef<bool()>> checkpoint) {
    bool cancelled = false;
    std::size_t remaining = 4096;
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

loia::Expected<PlaybackScore, PlaybackBuildError>
PlaybackScoreBuilder::build(Score *score, loia::Optional<loia::FnRef<bool()>> checkpoint,
                            loia::Optional<loia::FnRef<bool(std::uint64_t)>> charge_bytes) const {
    PlaybackScore result;
    if (!score) return result;

    std::uint64_t charged_bytes = 0;
    bool cancelled = false;
    bool budget_exceeded = false;
    const auto charge_growth = [&]() -> bool {
        if (budget_exceeded) return false;
        if (!charge_bytes) return true;
        const std::uint64_t current = score_working_bytes(result);
        if (current > charged_bytes) {
            const std::uint64_t delta = current - charged_bytes;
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

    FlatStore store{result, {}, on_grow};
    store.progress.checkpoint = active_checkpoint;
#ifdef ENGRAVE_PLAYBACK_HARNESS
    auto dump_note_cb = [this](const muse::mpe::TrackEvents &track, const muse::mpe::NoteRecord &note,
                               const muse::mpe::ArticulationMap &articulations) { return dump_note(track, note, articulations); };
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
} // namespace mu::engraving
