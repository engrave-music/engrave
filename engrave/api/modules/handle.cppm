export module engrave:handle;

import :value;
import loia.compare;
import loia.core;
import loia.text;

export namespace engrave {

// An element's id: the two values the writer stores in an MSCX <eid>, high half
// first. Ids are document-scoped, so two documents can hand out equal ones. A
// default-constructed ElementId is the id "A_A", not "no id": an element without
// one is never handed out.
struct ElementId {
    loia::u64 hi = 0;
    loia::u64 lo = 0;

    constexpr auto operator<=>(const ElementId &) const noexcept = default;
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
// When printed is true, index 0 selects the pickup (excluded) measure and 1..N select printed bar numbers.
struct MeasureIndex {
    loia::i32 index = 0;
    bool printed = false;
};

struct StaffIndex {
    loia::i32 index = 0;
};

enum struct StepName { C, D, E, F, G, A, B };

struct SpelledPitch {
    StepName step = StepName::C;
    loia::i32 alter = 0;
    loia::i32 octave = 4;

    bool operator==(const SpelledPitch &) const = default;
};

// NOLINTNEXTLINE(readability-identifier-naming) -- Preserve the public PitchDomain spelling.
enum struct PitchDomain { Concert, Written, CONCERT = Concert, WRITTEN = Written };

// A note to enter. tpc is the concert-pitch spelling the engine keeps as tpc1; the
// written one follows the staff's transposition. Without it the key at the note's
// position decides, as it does when the same pitch is played in.
struct Pitch {
    loia::i32 pitch = 0;
    loia::Optional<loia::i32> tpc;
    loia::Optional<SpelledPitch> spelled; // replaces MIDI, mutually exclusive with tpc
};

struct PartIndex {
    loia::i32 index = 0;
};

struct Position {
    ElementId measure;
    Fraction offset;
    loia::i32 staff = 0;            // Zero-based; -1 when the endpoint has no track.
    loia::i32 voice = 0;            // Zero-based; -1 when the endpoint has no track.
    loia::i32 measure_index = -1;   // Zero-based in the selected score; -1 when unknown.
    loia::i32 printed_measure = -1; // 1-based printed bar number; 0 for pickup/excluded; -1 when unknown.

    bool operator==(const Position &) const = default;
};

struct RelativePosition {
    MeasureIndex measure{};
    loia::i32 staff = 0;
    loia::i32 voice = 0;
    Fraction offset{}; // whole-note units from the measure's start
};

// A live onset in the selected score. Note and occurrence indices are zero-based.
struct ElementAt {
    RelativePosition at;
    bool staff_explicit = false;
    bool offset_explicit = false;
    bool voice_explicit = false;
    loia::Optional<loia::i32> note_index;
    loia::Optional<Pitch> pitch;
    loia::Optional<loia::String> type;
    loia::Optional<loia::i32> index;
};

// An authored sub-element or decoration owned by a source element (e.g. a chord's
// stem/hook/dot, a tuplet's number, a spanner's segment, a measure's number/spacer,
// or a staff's bracket). Read and edited without requiring a layout pass.
struct AuthoredTargetRef {
    ElementId owner;
    loia::String role;
    loia::i32 ordinal = 0;
    loia::i32 subordinal = 0;
};

using Ref = loia::Variant<ElementId, Address, OpRef, MeasureIndex, StaffIndex, RelativePosition, PartIndex, ElementAt, AuthoredTargetRef>;
using EditAddress = loia::Variant<Address, RelativePosition>;
using EntryAddress = loia::Variant<SegmentAddress, RelativePosition>;

} // namespace engrave
