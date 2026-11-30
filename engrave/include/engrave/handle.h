#pragma once

#include <compare>
#include <variant>

#include <base/optional.h>
#include <base/str_view.h>
#include <base/string.h>
#include <base/traits.h>

#include <engrave/value.h>

namespace engrave {

// An element's id: the two values the writer stores in an MSCX <eid>, high half
// first. Ids are document-scoped, so two documents can hand out equal ones. A
// default-constructed ElementId is the id "A_A", not "no id": an element without
// one is never handed out.
struct ElementId {
    base::u64 hi = 0;
    base::u64 lo = 0;
    friend auto operator<=>(const ElementId &, const ElementId &) = default;
};

// The id's MSCX text, e.g. "Zt3Ql7kQ0f_BCAEMZTgx3K", so a value can be looked up
// in a saved score.
base::String to_string(const ElementId &id);
// The id that text names, or nothing when the text is not a valid id.
base::Optional<ElementId> element_id_from_string(base::StrView text);

// The master score, or one of its excerpts (linked parts).
struct ScoreSel {
    base::Optional<ElementId> excerpt; // unset: the master score
};

// A position in a measure. Segments have no id of their own (layout rebuilds
// them), so an operation that works at a position names it this way. staff and
// voice select the element within the segment; the segment itself is found from
// the measure, the tick and the kind. A tick with unrepresentable terms or a
// non-positive denominator is InvalidArgument.
struct SegmentAddress {
    ElementId measure;
    base::i32 staff = 0; // staff index, 0-based
    base::i32 voice = 0; // voice, 0-based
    Fraction tick;       // score position; components must fit int and denominator must be positive
    base::String kind;   // segment type token, e.g. "ChordRest"
};

// A page or a system of the layout. Read-only: layout recreates both.
struct PageAddress {
    ScoreSel score;
    base::i32 index = 0;
};

struct SystemAddress {
    ScoreSel score;
    base::i32 page = 0;
    base::i32 index = 0;
};

// A spanner's layout segment, likewise read-only.
struct SpannerSegmentAddress {
    ElementId spanner;
    base::i32 index = 0;
};

using Address = std::variant<SegmentAddress, PageAddress, SystemAddress, SpannerSegmentAddress>;

// The item-th element that the op-th operation of the same batch created.
struct OpRef {
    base::usize op = 0;
    base::usize item = 0;
};

// Edit selectors are zero-based and evaluated against the score at the step.
struct MeasureIndex {
    base::i32 index = 0;
};

struct StaffIndex {
    base::i32 index = 0;
};

struct RelativePosition {
    MeasureIndex measure{};
    base::i32 staff = 0;
    base::i32 voice = 0;
    Fraction offset{}; // whole-note units from the measure's start
};

using Ref = std::variant<ElementId, Address, OpRef, MeasureIndex, StaffIndex, RelativePosition>;
using EditAddress = std::variant<Address, RelativePosition>;
using EntryAddress = std::variant<SegmentAddress, RelativePosition>;

} // namespace engrave
