#pragma once

#include <loia/optional.h>
#include <loia/tuple.h>
#include <loia/types.h>
#include <loia/variant.h>
#include <loia/vec.h>

#include <engrave/error.h>
#include <engrave/handle.h>
#include <engrave/ops/measures.h>
#include <engrave/ops/notes.h>
#include <engrave/ops/parts.h>
#include <engrave/ops/property.h>
#include <engrave/ops/spanners.h>
#include <engrave/ops/text.h>

namespace engrave {

namespace detail {
template <typename... Groups>
struct OpVariant;

template <typename... Ops>
struct OpVariant<loia::Tuple<Ops...>> {
    using type = loia::Variant<Ops...>;
};

template <typename... A, typename... B, typename... Rest>
struct OpVariant<loia::Tuple<A...>, loia::Tuple<B...>, Rest...> : OpVariant<loia::Tuple<A..., B...>, Rest...> {};
} // namespace detail

// One operation of an edit batch. Each group of operations is declared in its
// own header under engrave/ops/.
using Op = detail::OpVariant<PropertyOps, NoteOps, MeasureOps, PartOps, SpannerOps, TextOps>::type;

// Operations prepared together and applied in order.
struct Batch {
    loia::Vec<Op> ops;
    loia::Optional<ScoreSel> scope; // unset allows document-wide IDs and resolves ordinals in the master
};

// What one operation of a committed batch did.
struct OpResult {
    // The elements it created, in the order an OpRef{op, item} names them. An
    // element that takes no id (see handle.h), or that a later operation of the
    // batch removed, has none.
    loia::Vec<loia::Optional<ElementId>> created;
};

struct BatchRejection {
    loia::usize op_index = 0;
    Error error;
};

struct EditResult {
    loia::usize applied = 0;
    loia::Optional<BatchRejection> rejection;
    loia::u64 revision = 0;  // the document's revision after the batch
    loia::Vec<OpResult> ops; // one per operation
    // The ids the batch handed out and dropped, sorted. A dropped id is replaced
    // when a new element took its place: a duration change rebuilds a chord.
    loia::Vec<ElementId> created;
    loia::Vec<ElementId> removed;
    loia::Vec<ElementId> replaced;
    // Warnings the engine gave while it ran the batch.
    loia::Vec<Diagnostic> diagnostics;
};

} // namespace engrave
