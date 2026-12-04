// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <loia/fn.h>
#include <loia/hash_map.h>

#include "engraving/dom/location.h"
#include "engraving/infrastructure/eid.h"
#include <engrave/error.h>

namespace mu::engraving {
struct BracketItem;
struct Chord;
struct ChordRest;
struct EngravingObject;
struct Measure;
struct Note;
struct Score;
struct Spanner;
} // namespace mu::engraving

namespace mu::engraving::write {
struct Write470Features {
    bool lyrics = false, slurs = false, ties = false, dynamics = false, dashed_bars = false;
    bool grand_staff = false, vocal_staves = false, names = false, force_names = false, jianpu = false;
};

// Absolute endpoints use the reader's measure and chord-local note ordinals.
// The connector carries destination.to_relative(source), including the destination grace index.
using Write470Location = Location;

struct Write470NoteParenMerge {
    loia::Vec<int> note_indices;
    // First source group owns the emitted pair. Later groups contribute missing authored fields.
    loia::Vec<unsigned> source_ordinals;
};

using ParenthesisAliases = loia::HashMap<EID, EID>;

struct Write470SpannerPlacement {
    const Spanner *spanner;
    bool start;
    Write470Location location;
    Write470Location relative_destination;
};

using Write470Voice = loia::Pair<const Measure *, track_idx_t>;

struct Write470InstrumentName {
    bool long_name;
    int position;
    loia::String xml_text;
};

struct Write470ScorePlan {
    Write470Features features;
    loia::HashMap<const Chord *, loia::Vec<Write470NoteParenMerge>> note_paren_groups;
    ParenthesisAliases parenthesis_aliases;
    loia::HashMap<const Note *, loia::Vec<Write470SpannerPlacement>> note_connectors;
    loia::HashMap<const ChordRest *, loia::Vec<Write470SpannerPlacement>> chordrest_connectors;
    loia::HashMap<Write470Voice, loia::Vec<Write470SpannerPlacement>> voice_events;
    // Missing lanes up to the highest scheduled voice must have a voice element.
    loia::HashSet<Write470Voice> empty_voice_tracks;
    loia::Vec<loia::Pair<track_idx_t, track_idx_t>> legacy_excerpt_tracks;
    loia::HashMap<const BracketItem *, loia::String> bracket_colors;
    // The owner is the Part, InstrumentChange or StaffState that writes this Instrument.
    loia::HashMap<const EngravingObject *, loia::Vec<Write470InstrumentName>> legacy_instrument_names;
};

struct Write470Refusal {
    engrave::ErrorCode code;
    loia::String message;
};

struct Write470Plan {
    loia::HashMap<const Score *, Write470ScorePlan> scores;
    loia::Vec<engrave::ExportWarning> warnings;
    loia::Optional<Write470Refusal> refusal;
};

// Validators run after feature discovery and may capture the selected score and archive format.
// A non-empty result refuses the owning score with that diagnostic detail. An active WriteBudget may interrupt traversal with WriteBudgetStop.
using Write470Validator = loia::FnRef<loia::Optional<loia::String>(const Score &, const Write470Features &) const>;
Write470Plan build_write470_plan(const Score &selected, loia::Optional<Write470Validator> style = loia::nullopt,
                                 loia::Optional<Write470Validator> chord_list = loia::nullopt);
} // namespace mu::engraving::write
