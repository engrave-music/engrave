export module engrave:edit;

import :error;
import :handle;
import :ops;
import :lint;
import loia.containers.seq;
import loia.core;

namespace engrave::detail {
template <typename... Groups>
struct OpVariant;

template <typename... Ops>
struct OpVariant<loia::Tuple<Ops...>> {
    using type = loia::Variant<Ops...>;
};

template <typename... A, typename... B, typename... Rest>
struct OpVariant<loia::Tuple<A...>, loia::Tuple<B...>, Rest...> : OpVariant<loia::Tuple<A..., B...>, Rest...> {};
} // namespace engrave::detail

export namespace engrave {

// One operation of an edit batch.
using Op = detail::OpVariant<PropertyOps, NoteOps, MeasureOps, PartOps, SpannerOps, TextOps, PhraseOps, AudioOps, LayoutOps>::type;

// Operations prepared together and applied in order.
struct Batch {
    loia::Vec<Op> ops;
    loia::Optional<ScoreSel> scope; // unset allows document-wide IDs and resolves ordinals in the master
};

// What one operation of a committed batch did.
struct OpResult {
    // The elements it created, in the order an OpRef{op, item} names them. An
    // element that takes no id (see handle.cppm), or that a later operation of the
    // batch removed, has none.
    loia::Vec<loia::Optional<ElementId>> created;
};

struct BatchRejection {
    loia::usize op_index = 0;
    Error error;
};

struct DroppedOverride {
    ElementId owner;
    loia::u32 role;
    loia::u32 ordinal;
    loia::u32 direction;
    loia::u32 subordinal;
    loia::i32 property;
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
    loia::Vec<DroppedOverride> dropped_overrides;
    loia::Vec<LintFinding> findings;
};

} // namespace engrave
