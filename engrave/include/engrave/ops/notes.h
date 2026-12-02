#pragma once

#include <loia/optional.h>
#include <loia/tuple.h>
#include <loia/types.h>
#include <loia/vec.h>

#include <engrave/handle.h>
#include <engrave/value.h>

namespace engrave {

// A note to enter. tpc is the concert-pitch spelling the engine keeps as tpc1; the
// written one follows the staff's transposition. Without it the key at the note's
// position decides, as it does when the same pitch is played in.
struct Pitch {
    loia::i32 pitch = 0;
    loia::Optional<loia::i32> tpc;
};

// Enters a chord, or a rest when there are no pitches, on the pitched staff and
// voice named by a RelativePosition or ChordRest SegmentAddress. It is the
// engine's note entry: what already holds the position is shortened or filled up with
// rests, a duration that reaches past a barline is split there and tied, and a rest is
// entered the same way. The operation reports the chord or rest first among what it
// created (for an OpRef of a later operation), then its notes in input order.
// Any continuation pieces follow in score order, each with its own notes.
struct EnterNotes {
    EditAddress at;
    Fraction duration; // of a whole note, e.g. {1, 4} for a quarter
    loia::Vec<Pitch> pitches;
};

// Native grace spellings with fixed values carry the written denominator in their name.
// NOLINTNEXTLINE(readability-identifier-naming) -- Preserve the public GraceKind spelling.
enum struct GraceKind { Appoggiatura, Acciaccatura, Grace4, Grace8After, Grace16, Grace16After, Grace32, Grace32After };

struct GraceEntry {
    GraceKind kind = GraceKind::Appoggiatura;
    Fraction written_duration;
    loia::Vec<Pitch> pitches;
};

// Adds a grace chord to a principal chord. Before- and after-graces play in
// insertion order on their respective side. The result lists the new chord, then its notes.
struct AddGraceChord {
    Ref principal;
    GraceEntry grace;
    // For an after-grace on a held event, anchor to the piece ending at this score tick.
    loia::Optional<Fraction> event_end;
};

struct DrumKey {
    loia::i32 key = 0; // MIDI key in the staff's drumset
};

// An empty key list enters rests. Notes stay in the requested voice and in one
// measure and tuplet. The first key determines the single stem direction of the chord.
struct EnterDrums {
    EntryAddress at;
    Fraction duration;
    loia::Vec<DrumKey> keys;
};

// Sets the pitch and the spelling of a note through the engine's own pitch change,
// which reaches the note's linked copies in the other scores. A tied note changes on
// its own, as it does when the score's pitch keys move it, and a note of a tablature
// or of a drum set keeps its pitch: those are set with their fret, string or drum.
struct SetPitch {
    Ref note;
    loia::i32 pitch = 0;
    loia::Optional<loia::i32> tpc;
};

// Changes the length of a chord or of a rest: the freed time is filled with rests, and
// a longer length is split at the barlines and tied.
struct SetDuration {
    Ref chord_rest;
    Fraction duration;
};

// Removes an element the way Delete does in the score. What can be removed is the
// engine's decision: a chord becomes a rest of its length, one note of a chord goes
// alone, and a rest of the first voice stays.
struct Remove {
    Ref target;
};

using NoteOps = loia::Tuple<EnterNotes, SetPitch, SetDuration, Remove, AddGraceChord, EnterDrums>;

} // namespace engrave
