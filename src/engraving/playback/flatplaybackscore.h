// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <stdint.h>

#include <loia/expected.h>
#include <loia/fn.h>
#include <loia/optional.h>
#include <loia/string.h>
#include <loia/types.h>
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

struct PlaybackBuildError {
    enum class Kind : loia::u8 {
        Cancelled,
        StoreLimit,
        BudgetLimit,
    };

    Kind kind = Kind::Cancelled;
    const char *message = "";
};

//! NOTE: the flat playback store of one export: one TrackEvents per legacy model track, sorted by id.
//! A track is created exactly when the legacy model creates its map entry during the shared walk
struct PlaybackScore {
    PlaybackContextPtr context;
    loia::Vec<loia::Pair<InstrumentTrackId, muse::mpe::TrackEvents>> tracks;

    //! Finds or creates the track; the reference is valid until the next track is created
    muse::mpe::TrackEvents &track(const InstrumentTrackId &id);
    const muse::mpe::TrackEvents *find(const InstrumentTrackId &id) const;
    // Drains nontrivial owners before freeing buffers. Always finishes cleanup; returns false if checkpoint cancelled.
    bool release(loia::Optional<loia::FnRef<bool()>> checkpoint = loia::nullopt);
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

    // checkpoint runs between walk steps and inside the freeze loops; returning true aborts and discards
    // the partial store. charge_bytes, when set, receives incremental flat-store buffer growth in bytes
    // and returns false when the working-memory budget is exceeded. Returns StoreLimit when a buffer would
    // leave the uint32 format. An empty score gives an empty store.
    loia::Expected<PlaybackScore, PlaybackBuildError> build(Score *score, loia::Optional<loia::FnRef<bool()>> checkpoint = loia::nullopt,
                                                            loia::Optional<loia::FnRef<bool(uint64_t)>> charge_bytes = loia::nullopt) const;
};
} // namespace mu::engraving
