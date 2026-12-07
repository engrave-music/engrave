#pragma once

#include <loia/optional.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/variant.h>

#include <engrave/value.h>

namespace engrave {

// An element's id: the two values the writer stores in an MSCX <eid>, high half
// first. Ids are document-scoped, so two documents can hand out equal ones. A
// default-constructed ElementId is the id "A_A", not "no id": an element without
// one is never handed out.
struct ElementId {
    loia::u64 hi = 0;
    loia::u64 lo = 0;

    constexpr bool operator==(const ElementId &) const noexcept = default;
    constexpr bool operator!=(const ElementId &) const noexcept = default;

    constexpr bool operator<(const ElementId &other) const noexcept { return hi != other.hi ? hi < other.hi : lo < other.lo; }

    constexpr bool operator<=(const ElementId &other) const noexcept { return !(other < *this); }

    constexpr bool operator>(const ElementId &other) const noexcept { return other < *this; }

    constexpr bool operator>=(const ElementId &other) const noexcept { return !(*this < other); }
};

// The id's MSCX text, e.g. "Zt3Ql7kQ0f_BCAEMZTgx3K", so a value can be looked up
// in a saved score.
loia::String to_string(const ElementId &id);
// The id that text names, or nothing when the text is not a valid id.
loia::Optional<ElementId> element_id_from_string(loia::StrView text);

// The master score, or one of its excerpts (linked parts).
struct ScoreSel {
    loia::Optional<ElementId> excerpt; // unset: the master score
};

// A position in a measure. Segments have no id of their own (layout rebuilds
// them), so an operation that works at a position names it this way. staff and
// voice select the element within the segment; the segment itself is found from
// the measure, the tick and the kind. A tick with unrepresentable terms or a
// non-positive denominator is InvalidArgument.
struct SegmentAddress {
    ElementId measure;
    loia::i32 staff = 0; // staff index, 0-based
    loia::i32 voice = 0; // voice, 0-based
    Fraction tick;       // score position; components must fit int and denominator must be positive
    loia::String kind;   // segment type token, e.g. "ChordRest"
};

// A page or a system of the layout. Read-only: layout recreates both.
struct PageAddress {
    ScoreSel score;
    loia::i32 index = 0;
};

struct SystemAddress {
    ScoreSel score;
    loia::i32 page = 0;
    loia::i32 index = 0;
};

// A spanner's layout segment, likewise read-only.
struct SpannerSegmentAddress {
    ElementId spanner;
    loia::i32 index = 0;
};

using Address = loia::Variant<SegmentAddress, PageAddress, SystemAddress, SpannerSegmentAddress>;

// The item-th element that the op-th operation of the same batch created.
struct OpRef {
    loia::usize op = 0;
    loia::usize item = 0;
};

// Edit selectors are zero-based and evaluated against the score at the step.
struct MeasureIndex {
    loia::i32 index = 0;
};

struct StaffIndex {
    loia::i32 index = 0;
};

struct RelativePosition {
    MeasureIndex measure{};
    loia::i32 staff = 0;
    loia::i32 voice = 0;
    Fraction offset{}; // whole-note units from the measure's start
};

using Ref = loia::Variant<ElementId, Address, OpRef, MeasureIndex, StaffIndex, RelativePosition>;
using EditAddress = loia::Variant<Address, RelativePosition>;
using EntryAddress = loia::Variant<SegmentAddress, RelativePosition>;

} // namespace engrave
