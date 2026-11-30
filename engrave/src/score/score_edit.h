// SPDX-License-Identifier: GPL-3.0-only
// Native DOM pitch editing for the persistent engraving score.
#pragma once

#include <stdexcept>

#include <base/string.h>
#include <base/traits.h>
#include <base/vec.h>

namespace mu::engraving {
struct MasterScore;
} // namespace mu::engraving

namespace music {

// A conservative dependency footprint in standard score measure order. When
// whole_part is false, first_measure/measure_count identify the affected full
// measures (all staves). When true the caller must treat the entire part as
// affected because a linked note lives in another master region (for example
// an excerpt) whose measure coordinates cannot be represented here.
struct ScoreEditScope {
    base::usize part_index = 0;
    base::usize first_measure = 0;
    base::usize measure_count = 0;
    bool whole_part = false;
};

struct PitchChange {
    base::String note_id;
    int pitch = 0;
};

struct NativePitchEdit {
    base::Vec<PitchChange> changes;
};

struct NativePitchResult {
    // Requested notes whose sounding MIDI pitch actually changed. Linked notes
    // may also have changed; they are covered by read_scopes/write_scopes.
    base::usize changed_notes = 0;
    base::Vec<ScoreEditScope> read_scopes;
    base::Vec<ScoreEditScope> write_scopes;
    bool requires_stable_structure = true;
};

struct NativeEditFailure : std::runtime_error {
    NativeEditFailure(const base::String &message, bool poisoned) : std::runtime_error(message.c_str()), poisoned_(poisoned) {}

    bool poisoned() const noexcept { return poisoned_; }

private:
    bool poisoned_;
};

// Validates and computes scopes without changing pitch or undo history. Caller
// must inspect, check revisions, then apply on one owner-thread turn without yielding.
NativePitchResult inspect_score_pitch_edit(mu::engraving::MasterScore *, const NativePitchEdit &);
// Applies a single bounded pitch edit. Every requested note is validated
// before the command starts; ordinary validation failures leave no partial edit.
// Unexpected transaction/layout exceptions throw NativeEditFailure(poisoned=true);
// callers must retire the document. Notes with ties, non-tie spanners, tablature/drum staves,
// cross-staff displacement or grace-note chords are rejected with
// std::runtime_error. Bad IDs, duplicate IDs, out-of-range pitches, empty or
// larger-than-256 batches and a null score throw std::invalid_argument.
// Read-only scores and locked or already-active batches are rejected.
// Requires execution on the master score's owner thread.
NativePitchResult apply_score_pitch_edit(mu::engraving::MasterScore *score, const NativePitchEdit &edit);

} // namespace music
