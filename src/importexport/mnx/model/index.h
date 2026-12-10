// SPDX-License-Identifier: GPL-3.0-only
// The semantic index of an MNX document: the rules the schema cannot express, and the lookups
// the importer needs (see docs/mnx.md).
#pragma once

#include <loia/expected.h>
#include <loia/hash_map.h>
#include <loia/optional.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "mnx_model.h"
#include "rational.h"

namespace mu::iex::mnxio::model {

enum struct Severity : loia::u8 {
    ERROR,   // the document cannot be imported
    WARNING, // the document imports, but something is missing or ignored
};

// A semantic problem at a JSON pointer into the document.
struct Diagnostic {
    Severity severity = Severity::ERROR;
    loia::String pointer;
    loia::String message;
};

// Where an event sits in its sequence.
enum struct EventContainer : loia::u8 {
    SEQUENCE, // directly in the sequence content
    TUPLET,
    GRACE,
    TREMOLO, // a multi-note tremolo
};

// A rhythmic position in the global measure order. A grace index of 0 is the beat itself;
// grace notes before it count back from 1 (the one nearest the beat).
struct Position {
    loia::u32 measure = 0; // global measure index
    Rational fraction;     // within the measure
    loia::Optional<loia::u32> grace_index;
};

struct EventEntry {
    const Event *event = nullptr;
    loia::u32 part = 0;
    loia::u32 measure = 0;
    loia::u32 sequence = 0;
    EventContainer container = EventContainer::SEQUENCE;
    Rational start;    // metric time from the start of the measure
    Rational duration; // actual duration, with tuplet and tremolo ratios applied
    loia::u32 grace_index = 0;
    int ottava_shift = 0; // octaves to add to the written pitch for the sounding pitch (negated ottava)
    loia::String pointer;
};

template <class T>
struct NoteEntry {
    const T *note = nullptr;
    loia::u32 event = 0; // index into Index::events
    loia::u32 index = 0; // index within the event's notes or kit notes
};

struct BeamEntry {
    const Beam *beam = nullptr; // the top-level beam containing the event
    int start_level = 0;        // the shallowest beam level (1 = primary) that starts at the event, 0 if none
};

template <class Value>
using IdMap = loia::HashMap<loia::String, Value>;

// Lookups into a document. It points into the document's vectors, which must stay unchanged
// (moving the Root is fine; copying or mutating it is not) while the index is in use.
struct Index {
    loia::Vec<EventEntry> events; // document order
    loia::Vec<NoteEntry<Note>> notes;
    loia::Vec<NoteEntry<KitNote>> kit_notes;
    loia::HashMap<const Event *, loia::u32> event_of;
    IdMap<loia::u32> event_ids;
    IdMap<loia::u32> note_ids;
    IdMap<loia::u32> kit_note_ids;
    IdMap<loia::u32> measure_ids; // global measures
    IdMap<loia::u32> part_ids;
    IdMap<loia::u32> layout_ids;
    IdMap<BeamEntry> beams; // by event id
    loia::Vec<loia::String> lyric_line_order;
    loia::Vec<loia::Optional<loia::u32>> time_from; // per global measure: the measure whose time applies
    loia::Vec<loia::Optional<loia::u32>> key_from;  // per global measure: the measure whose key applies

    inline const EventEntry &entry(const Event &event) const { return events[event_of.at(&event)]; }

    const EventEntry *find_event(loia::StrView id) const;
    const NoteEntry<Note> *find_note(loia::StrView id) const;
    const NoteEntry<KitNote> *find_kit_note(loia::StrView id) const;
    loia::Optional<loia::u32> find_measure(loia::StrView id) const;
    loia::Optional<loia::u32> find_part(loia::StrView id) const;
    loia::Optional<loia::u32> find_layout(loia::StrView id) const;
    const BeamEntry *find_beam(loia::StrView event_id) const;
};

// -1, 0 or 1 as `lhs` is before, at or after `rhs`. With `rhs_includes_trailing_grace`, a right
// position on a beat (grace index 0) also covers the grace notes after it at the same fraction.
int compare(const Position &lhs, const Position &rhs, bool rhs_includes_trailing_grace = false);

struct IndexOptions {
    // Whether ottava spans honour the grace index and voice they target. The importer turns both
    // off because MuseScore cannot target grace notes or voices with ottavas.
    bool ottavas_respect_grace_targets = true;
    bool ottavas_respect_voice_targets = true;
};

struct Indexed {
    Index index;
    loia::Vec<Diagnostic> warnings;
};

// Checks the document's semantic rules and indexes it. Fails with every diagnostic (errors
// and warnings) when any error is found.
loia::Expected<Indexed, loia::Vec<Diagnostic>> build_index(const Root &root, const IndexOptions &options = {});

// The time signature and key in effect at a global measure, if any is set at or before it.
const Time *current_time(const Root &root, const Index &index, loia::u32 measure);
const Key *current_key(const Root &root, const Index &index, loia::u32 measure);
// The bar length at a global measure: its current time signature, or 4/4 without one.
Rational measure_length(const Root &root, const Index &index, loia::u32 measure);

} // namespace mu::iex::mnxio::model
