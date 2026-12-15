// SPDX-License-Identifier: GPL-3.0-only
export module engrave.io.mnx.model;

export import :support;
export import :schema;

import loia;

export namespace engrave::io::mnx::model {

// Musical values computed from MNX model objects: durations, time signatures and pitches.

// The length of a note value in whole notes (a quarter is 1/4), dots included.
Rational duration_of(const NoteValue &value);
// `multiple` times the note value.
Rational duration_of(const NoteValueQuantity &quantity);
// The bar length of a time signature in whole notes.
Rational duration_of(const Time &time);
// The time ratio a tuplet applies to its content (outer / inner). The inner value must not be
// zero (build_index checks).
Rational tuplet_ratio(const Tuplet &tuplet);

// The number of flags (or beams) a note value carries.
int flag_count(NoteValueBase base);

// A spelled pitch.
struct SpelledPitch {
    Step step = Step::C;
    int octave = 4;
    int alter = 0;
    bool operator==(const SpelledPitch &) const = default;
};

// Diatonic step index with C = 0 through B = 6 (the schema lists steps A to G).
int step_index(Step step);
// The step at a diatonic index, taken modulo 7.
Step step_at(int index);

SpelledPitch spelled(const Pitch &pitch);
// Whether two pitches sound the same (identical or enharmonically equivalent in 12-EDO).
bool same_pitch(const Pitch &lhs, const Pitch &rhs);
// The pitch as 12-EDO half-steps from middle C's octave base, for comparing sounded heights.
int semitones(const Pitch &pitch);

// The key signature, in fifths, a transposing part shows for a concert key.
int transposed_key(const PartTransposition &transposition, int concert_fifths);
// The written pitch of a note in a part with this transposition when the concert key is
// `concert_fifths`. Without a transposition the written pitch is the stored pitch.
SpelledPitch written_pitch(const Note &note, const loia::Optional<PartTransposition> &transposition, int concert_fifths);

// System layouts flattened into staff and group spans. Ported from mnxdom's LayoutHelpers.h
// (MIT, Robert Patterson).

// A staff of a part.
struct StaffKey {
    loia::String part;
    int staff = 1;
    bool operator==(const StaffKey &) const = default;
};

// The part staves a layout staff shows, in source order, or nothing when a part staff appears
// more than once without a distinct voice on every occurrence.
loia::Optional<loia::Vec<StaffKey>> staff_keys(const Staff &staff);

// The layout's staves in visual (depth-first) order.
loia::Vec<const Staff *> flatten_staves(const SystemLayout &layout);

// How a group joins the barlines of its staves.
enum struct BarlineOverride {
    NONE,
    UNIFIED,
    MENSURSTRICH,
};

// Whether every staff in the group comes from one part.
bool is_part_group(const StaffGroup &group);
BarlineOverride barline_override(const StaffGroup &group);

// A staff or group of a flattened layout, covering staff indices [start, end].
struct LayoutSpan {
    enum struct Kind { STAFF, GROUP };
    Kind kind = Kind::STAFF;
    loia::usize start = 0;
    loia::usize end = 0;
    // The content tree level: groups at their container's depth, staves one deeper, so root-level
    // groups have depth 0 and ungrouped staves depth 1.
    loia::usize depth = 0;
    loia::Optional<loia::String> label;
    loia::Optional<StaffLabelref> labelref;
    loia::Optional<StaffSymbol> symbol;
    BarlineOverride barline = BarlineOverride::NONE;
    loia::Optional<loia::Vec<StaffKey>> sources; // staff spans only
};

// The spans of a layout sorted by start index, then depth (outer groups first). Groups without
// staves are skipped.
loia::Vec<LayoutSpan> layout_spans(const SystemLayout &layout);
// A layout synthesized from the parts: each part's staves, braced and unified when it has more
// than one.
loia::Vec<LayoutSpan> default_layout_spans(const Root &root);
// The layout that shows every part staff once, in part order, if there is one.
const SystemLayout *full_score_layout(const Root &root);

// Walking a sequence's content with MNX timing. Ported from mnxdom's WalkSequenceContent.h
// (MIT, Robert Patterson).

struct WalkContext {
    Rational elapsed;      // metric time from the start of the sequence
    Rational ratio{1};     // accumulated tuplet (and tremolo) time ratio
    bool in_grace = false; // inside grace note content
};

enum struct WalkControl {
    CONTINUE,
    SKIP_CHILDREN, // do not descend into this item's content
    STOP,          // end the walk; walk_sequence returns false
};

struct WalkHooks {
    // Called for every item of a content list (a sequence's or a tuplet's) before its children or
    // its time are taken. The events inside grace notes and tremolos are not content items; they
    // reach only on_event.
    loia::Optional<loia::FnRef<WalkControl(const SequenceItem &item, WalkContext &context)>> on_item = loia::nullopt;
    // Called for each event with its start and actual (ratio-scaled) duration; false stops.
    loia::Optional<loia::FnRef<bool(const Event &event, const Rational &start, const Rational &duration, WalkContext &context)>> on_event =
        loia::nullopt;
    // Called when the sequence is a full-measure rest; false stops.
    loia::Optional<loia::FnRef<bool(const FullMeasureRest &rest, const Rational &start, const Rational &duration, WalkContext &context)>>
        on_full_measure = loia::nullopt;
    // Called for every content list item after its children and its time.
    loia::Optional<loia::FnRef<void(const SequenceItem &item, WalkContext &context)>> on_after_item = loia::nullopt;
};

// Walks `sequence` in document order. Grace notes take no time; tuplets scale their content by
// outer / inner; a multi-note tremolo scales its events by 1 / multiple and always spans its
// outer value. `full_measure_length` is the length of a full-measure rest (the bar length).
// The document must have passed build_index. Returns false if a hook stopped the walk.
bool walk_sequence(const Sequence &sequence, const Rational &full_measure_length, const WalkHooks &hooks, WalkContext *context = nullptr);

// The semantic index of an MNX document: the rules the schema cannot express, and the lookups
// the importer needs (see docs/mnx.md).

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
// while the index is in use. build_index makes one for model tests and diagnostics; importers
// take a ValidatedMnxIndex, the only type that pairs an index with the root it was built from.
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

    // The entry of an event of the indexed document, or null for any other event.
    const EventEntry *find_event(const Event &event) const;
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

// Reading and writing MNX documents (see docs/mnx.md).

// Why a text is not an MNX document: invalid JSON or a schema violation.
struct ReadError {
    loia::String message;   // formatted error with line, column and the offending text
    loia::usize offset = 0; // byte offset of the error in the input
};

// Reads an MNX document. A leading UTF-8 byte order mark is skipped. The read enforces the
// MNX schema (docs/mnx.md lists the deliberate departures); it does not check the semantic
// rules, which build_index does.
loia::Expected<Root, ReadError> read_document(loia::StrView text);

// Writes a document as compact JSON, omitting absent optional members.
loia::String write_document(const Root &root);

// A document that passed indexing, sealed with its index and the warnings found. The index
// points into the root, so the pair is made only by validate() or load_document() and is never
// copied: no caller can hand an importer a root and an index that do not belong together. The
// root and index live on the heap, so moving a ValidatedMnxIndex never moves the indexed data.
struct ValidatedMnxIndex {
    ValidatedMnxIndex() = delete;
    ValidatedMnxIndex(const ValidatedMnxIndex &) = delete;
    ValidatedMnxIndex &operator=(const ValidatedMnxIndex &) = delete;
    ValidatedMnxIndex(ValidatedMnxIndex &&) noexcept = default;
    ValidatedMnxIndex &operator=(ValidatedMnxIndex &&) noexcept = default;
    ~ValidatedMnxIndex() = default;

    inline const Root &root() const { return state_->root; }

    inline const Index &index() const { return state_->index; }

    inline const loia::Vec<Diagnostic> &warnings() const { return state_->warnings; }

    // Checked lookups: null or nullopt when the document has no such entity.
    inline const EventEntry *find_event(const Event &event) const { return state_->index.find_event(event); }

    inline const EventEntry *find_event(loia::StrView id) const { return state_->index.find_event(id); }

    inline const NoteEntry<Note> *find_note(loia::StrView id) const { return state_->index.find_note(id); }

    inline const NoteEntry<KitNote> *find_kit_note(loia::StrView id) const { return state_->index.find_kit_note(id); }

    inline const BeamEntry *find_beam(loia::StrView event_id) const { return state_->index.find_beam(event_id); }

    inline loia::Optional<loia::u32> find_measure(loia::StrView id) const { return state_->index.find_measure(id); }

    inline loia::Optional<loia::u32> find_part(loia::StrView id) const { return state_->index.find_part(id); }

    inline loia::usize measure_count() const { return state_->root.global.measures.size(); }

    // The bar length and concert key at a global measure; 4/4 and nothing past the last measure.
    Rational measure_length(loia::u32 measure) const;
    const Key *current_key(loia::u32 measure) const;

private:
    struct State {
        Root root;
        Index index;
        loia::Vec<Diagnostic> warnings;
    };

    inline explicit ValidatedMnxIndex(loia::Box<State> state) : state_(loia::move(state)) {}

    friend loia::Expected<ValidatedMnxIndex, loia::Vec<Diagnostic>> validate(Root &&root, const IndexOptions &options);

    loia::Box<State> state_;
};

// Checks and indexes a document it takes over. Fails with every diagnostic (errors and warnings)
// when any error is found.
loia::Expected<ValidatedMnxIndex, loia::Vec<Diagnostic>> validate(Root &&root, const IndexOptions &options = {});

// Why a text could not be loaded: a read error, or the semantic errors build_index found,
// one per line as "<pointer>: <message>".
struct LoadError {
    loia::String message;
};

// Reads and validates an MNX document.
loia::Expected<ValidatedMnxIndex, LoadError> load_document(loia::StrView text, const IndexOptions &options = {});

} // namespace engrave::io::mnx::model
