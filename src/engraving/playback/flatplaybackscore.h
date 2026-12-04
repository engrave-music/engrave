// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>

#include <loia/fn.h>
#include <loia/optional.h>
#include <loia/string.h>
#include <loia/unique_fn.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "../types/types.h"
#include "mpe/articulationprofilebundle.h"
#include "mpe/events.h"
#include "mpe/flatevents.h"
#include "playbackcontext.h"

namespace mu::engraving {
struct Score;

//! NOTE: the flat playback store of one export: one TrackEvents per legacy model track, sorted by id.
//! A track is created exactly when the legacy model creates its map entry during the shared walk
struct PlaybackScore {
    PlaybackContextPtr context;
    loia::Vec<loia::Pair<InstrumentTrackId, muse::mpe::TrackEvents>> tracks;

    //! Finds or creates the track; the reference is valid until the next track is created
    muse::mpe::TrackEvents &track(const InstrumentTrackId &id);
    const muse::mpe::TrackEvents *find(const InstrumentTrackId &id) const;
    // Drains nontrivial owners before freeing buffers. If a poll throws, finish cleanup and rethrow.
    void release(loia::Optional<loia::FnRef<void()>> checkpoint = loia::nullopt);
};

//! Builds an export snapshot on the score's owner thread.
struct PlaybackScoreBuilder {
    // Resolved profile data, owned by this builder.
    muse::mpe::ArticulationProfileBundle profiles;
    bool play_repeats = true;
    bool metronome_enabled = false;
#ifdef ENGRAVE_PLAYBACK_HARNESS
    // Test only: installed as FreezeProgress::dump_note for the whole build (new-path dump A)
    loia::UniqueFn<loia::String(const muse::mpe::TrackEvents &, const muse::mpe::NoteRecord &, const muse::mpe::ArticulationMap &) const>
        dump_note;
#endif

    // checkpoint runs between walk steps and inside the freeze loops and may throw to abort; the partial store
    // is then discarded. charge_bytes, when set, receives incremental flat-store buffer growth in bytes as
    // tracks and buffers expand and may throw to enforce working-memory budgets. Throws muse::mpe::StoreLimit
    // when a buffer would leave the uint32 format. An empty score gives an empty store
    PlaybackScore build(Score *score, loia::Optional<loia::FnRef<void()>> checkpoint = loia::nullopt,
                        loia::Optional<loia::FnRef<void(std::uint64_t)>> charge_bytes = loia::nullopt) const;
};
} // namespace mu::engraving
