#pragma once

#include <tuple>

#include <base/optional.h>
#include <base/string.h>
#include <base/utility.h>
#include <base/vec.h>

#include <engrave/handle.h>
#include <engrave/value.h>

namespace engrave {

// Spanners, ties and tuplets.

// Adds a spanner of an element type (its name as describe() gives it: "Slur",
// "HairPin", "Pedal", "TextLine", "Ottava", ...) from start to end. A slur spans
// two chords or rests; a spanner the engine anchors to a segment starts at the
// segment of start and ends at the segment of end, on the staff of start, and
// reaches the linked staves the engine copies it to. The values in props are set
// as SetProperty sets them, once the spanner is in the score.
//
// A type the engine creates some other way (a tie, a glissando, a volta) is
// InvalidArgument: AddTie is the tie's operation.
struct AddSpanner {
    base::String type;
    Ref start;
    Ref end;
    base::Vec<base::Pair<base::String, Value>> props;
};

struct MeasureEnd {
    Ref measure;
};

// Places a segment-anchored line through the trailing edge of an authored measure.
struct AddSpannerToBarEnd {
    base::String type;
    Ref start;
    MeasureEnd end;
    base::Vec<base::Pair<base::String, Value>> props;
};

// The bracket spans both named measures, even when they are the same measure.
struct AddVolta {
    Ref first_measure;
    Ref last_measure;
    base::Vec<int> endings;
    bool closed = true;
};

// Ties note to the next note of the same pitch in its voice, and to the tie jump
// points when a repeat lies between them. It changes nothing else: EditRejected
// when the note is already tied, when nothing follows it, or when the note it
// would tie to already has a tie.
//
// The created tie takes a persisted id, so it appears in OpResult::created and
// EditResult::created and can be addressed by id or OpRef.
struct AddTie {
    Ref note;
    // An explicit destination must be a contiguous principal note of the same
    // pitch and track. Existing continuation ties lead to the source piece.
    base::Optional<Ref> end_note;
};

// Divides every chord or rest from first to last into a tuplet of actual notes in
// the time of normal: both name one voice, and the engine refuses a range that
// crosses a barline or a parent tuplet (EditRejected). The tuplet's number and
// bracket follow the score's style. The chord or rest it starts with is replaced
// by the tuplet's first element, so its id is in the batch's replaced.
struct AddTuplet {
    Ref first;
    Ref last;
    int actual = 3;
    int normal = 2;
};

using SpannerOps = std::tuple<AddSpanner, AddTie, AddTuplet, AddSpannerToBarEnd, AddVolta>;

} // namespace engrave
