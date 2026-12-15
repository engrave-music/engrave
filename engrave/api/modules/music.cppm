export module engrave:music;

import :handle;
import :query;
import :value;
import loia.compare;
import loia.containers.seq;
import loia.core;
import loia.mem;
import loia.text;

export namespace engrave {

struct PitchedNote {
    loia::i32 midi = 0;
    SpelledPitch concert;
    SpelledPitch written;
};

struct DrumNote {
    loia::i32 key = 0;
    loia::Optional<loia::String> kit_name;
};

struct TieLink {
    ElementId tie;
    loia::Optional<ElementId> other_note;
};

// What a note carries beside its pitch. head is a notehead group token ("cross",
// "diamond", ...); unset keeps the head the staff gives the note.
struct NoteAttrs {
    bool ghost = false;
    bool dead = false;
    loia::Optional<loia::String> head;

    bool operator==(const NoteAttrs &) const = default;
};

struct NoteMusic {
    ElementId id;
    loia::Variant<PitchedNote, DrumNote> pitch;
    loia::Optional<TieLink> incoming;
    loia::Optional<TieLink> outgoing;
    NoteAttrs attrs;
};

// Native grace spellings with fixed values carry the written denominator in their name.
// NOLINTNEXTLINE(readability-identifier-naming) -- Preserve the public GraceKind spelling.
enum struct GraceKind { Appoggiatura, Acciaccatura, Grace4, Grace8After, Grace16, Grace16After, Grace32, Grace32After };

struct DrumKey {
    loia::i32 key = 0; // MIDI key in the staff's drumset

    bool operator==(const DrumKey &) const = default;
};

struct GraceMusic {
    ElementId chord;
    GraceKind kind = GraceKind::Appoggiatura;
    Fraction written_duration;
    loia::Vec<NoteMusic> notes;
};

struct RestMusic {
    bool measure_rest = false;
    // A measure-repeat symbol refers to this many preceding measures.
    loia::Optional<loia::i32> measure_repeat_count;
};

struct ChordMusic {
    loia::Vec<NoteMusic> notes;
    loia::Vec<GraceMusic> before;
    loia::Vec<GraceMusic> after;
};

struct MusicEvent {
    ElementId id;
    Fraction offset; // From the start of the measure.
    Fraction written_duration;
    Fraction elapsed_duration;
    loia::Vec<ElementId> tuplet_path; // Outermost group first.
    loia::Variant<RestMusic, ChordMusic> body;
};

struct VoiceEvents {
    loia::i32 staff = 0;
    loia::i32 voice = 0;
    loia::Vec<MusicEvent> events;
};

struct StaffContext {
    loia::i32 staff = 0;
    loia::String part_name;
    loia::String instrument_id;
    Fraction time_sig;
    loia::i32 key = 0;
    Transposition transpose;
    bool uses_drumset = false;
    loia::String clef;
};

struct Position {
    ElementId measure;
    Fraction offset;
    loia::i32 staff = 0;          // Zero-based; -1 when the endpoint has no track.
    loia::i32 voice = 0;          // Zero-based; -1 when the endpoint has no track.
    loia::i32 measure_index = -1; // Zero-based in the selected score; -1 when unknown.

    bool operator==(const Position &) const = default;
};

enum struct MarkScope { SYSTEM, INSTRUMENT, STAFF, VOICE };

struct GraceAttachment {
    bool after = false;
    loia::i32 ordinal = 0;
    loia::Optional<ElementId> chord;

    bool operator==(const GraceAttachment &) const = default;
};

// One end of a mark. A read fills `at` and every id the end has. A write finds the
// chord or rest by `event` when it is set and at `at` otherwise (`at.measure` names
// the bar; `at.measure_index` is not consulted).
struct MarkAnchor {
    Position at;
    // The chord or rest the end attaches to, or the note itself for a line that joins notes.
    loia::Optional<ElementId> event;
    loia::Optional<GraceAttachment> grace; // one of the event's grace chords instead of the event
    loia::Optional<loia::i32> note;        // zero-based note of the chord, for a line that joins notes
    bool bar_end = false;                  // a line's end at the trailing edge of at.measure

    bool operator==(const MarkAnchor &) const = default;
};

// Mark vocabulary is listed by mark_vocabulary(). An empty subtype or symbol takes
// the kind's default when the mark is written.
struct DynamicMark {
    loia::String value; // "pp", "mf", "sfz", ... or the text of a custom dynamic
    loia::Optional<loia::String> custom_text;

    bool operator==(const DynamicMark &) const = default;
};

struct FermataMark {
    loia::String symbol;

    bool operator==(const FermataMark &) const = default;
};

struct HarmonyMark {
    loia::String text;

    bool operator==(const HarmonyMark &) const = default;
};

struct TextMark {
    enum struct Kind { EXPRESSION, STAFF, SYSTEM, REHEARSAL };
    Kind kind = Kind::EXPRESSION;
    loia::String text;

    bool operator==(const TextMark &) const = default;
};

struct ArticulationMark {
    loia::String symbol;
    bool ornament = false;

    bool operator==(const ArticulationMark &) const = default;
};

struct LyricMark {
    loia::Optional<loia::i32> verse; // zero-based; always set by a read, unset writes the lowest free verse
    loia::String text;
    loia::String syllabic; // "single", "begin", "middle" or "end"
    loia::Optional<Fraction> melisma_ticks;

    bool operator==(const LyricMark &) const = default;
};

struct ArpeggioMark {
    loia::String subtype;

    bool operator==(const ArpeggioMark &) const = default;
};

// A two-chord tremolo runs from Mark::start to Mark::end.
struct TremoloMark {
    loia::String subtype;
    bool two_chord = false;

    bool operator==(const TremoloMark &) const = default;
};

struct ClefMark {
    loia::String clef;

    bool operator==(const ClefMark &) const = default;
};

struct BarlineMark {
    loia::String subtype;

    bool operator==(const BarlineMark &) const = default;
};

struct SlurMark {
    loia::Optional<loia::String> direction; // "up" or "down"

    bool operator==(const SlurMark &) const = default;
};

struct HairpinMark {
    loia::String subtype;
    bool niente = false;
    loia::Optional<loia::String> begin_text;
    loia::Optional<loia::String> continue_text;

    bool operator==(const HairpinMark &) const = default;
};

struct GlissandoMark {
    loia::String subtype;
    loia::Optional<loia::String> text;

    bool operator==(const GlissandoMark &) const = default;
};

struct TrillMark {
    loia::String subtype;

    bool operator==(const TrillMark &) const = default;
};

struct OttavaMark {
    loia::String subtype;
    loia::Optional<loia::String> begin_text;
    loia::Optional<loia::String> continue_text;
    loia::Optional<loia::String> end_text;

    bool operator==(const OttavaMark &) const = default;
};

struct PedalMark {
    loia::Optional<loia::String> begin_text;
    loia::Optional<loia::String> continue_text;
    loia::Optional<loia::String> end_text;
    loia::Optional<loia::String> begin_hook;
    loia::Optional<loia::String> end_hook;

    bool operator==(const PedalMark &) const = default;
};

struct TextLineMark {
    loia::Optional<loia::String> begin_text;
    loia::Optional<loia::String> continue_text;
    loia::Optional<loia::String> end_text;
    loia::Optional<loia::String> begin_hook;
    loia::Optional<loia::String> end_hook;

    bool operator==(const TextLineMark &) const = default;
};

// A line the engine has no typed alternative for. Read-only.
struct OtherLineMark {
    loia::String type; // the element type name, e.g. "LetRing"
    loia::Optional<loia::String> subtype;

    bool operator==(const OtherLineMark &) const = default;
};

using MarkBody =
    loia::Variant<DynamicMark, FermataMark, HarmonyMark, TextMark, ArticulationMark, LyricMark, ArpeggioMark, TremoloMark, ClefMark,
                  BarlineMark, SlurMark, HairpinMark, GlissandoMark, TrillMark, OttavaMark, PedalMark, TextLineMark, OtherLineMark>;

// A marking of the score: a point mark at `start`, or a line (and a two-chord
// tremolo) from `start` to `end`. A dynamic, a hairpin and an expression text are
// written with `scope`, whose default is the one the engine gives them; every
// other kind derives its scope from what it is.
struct Mark {
    loia::Optional<ElementId> id;
    MarkScope scope = MarkScope::INSTRUMENT;
    MarkAnchor start;
    loia::Optional<MarkAnchor> end;
    MarkBody body;

    bool operator==(const Mark &) const = default;
};

struct MeasureMusic {
    MeasureInfo measure;
    bool repeat_start = false;
    bool repeat_end = false;
    loia::i32 repeat_count = 1;
    loia::Vec<SignatureInfo> signature_changes;
    loia::Vec<VoiceEvents> voices;
    loia::Vec<Mark> markings;
    loia::Optional<loia::String> layout_break;
};

struct TupletMusic {
    ElementId id;
    loia::i32 actual = 0;
    loia::i32 normal = 0;
    Fraction base_duration;
};

struct VoltaMusic {
    ElementId id;
    Position start; // start.measure and end.measure are the first and the last bar under the bracket
    Position end;
    loia::Vec<loia::i32> endings;
    bool closed = true;
};

struct MusicWindow {
    ScoreSel score;
    loia::u64 revision = 0;
    loia::Vec<StaffContext> staves;
    loia::Vec<MeasureMusic> measures;
    loia::Vec<TupletMusic> tuplets;
    loia::Vec<Mark> spanners; // lines, ordered by start
    loia::Vec<VoltaMusic> voltas;
};

struct MusicRange {
    ScoreSel score;
    loia::i32 first_measure = 0;
    loia::i32 measure_count = 1;
    loia::Vec<loia::i32> staves;     // Empty selects all staves.
    loia::Vec<loia::i32> voices;     // Empty selects all voices.
    bool clamp_to_score_end = false; // Shorten the count if the starting bar exists but fewer bars remain.
};

using EntryPitch = loia::Variant<SpelledPitch, DrumKey>;

struct PhraseNote {
    EntryPitch pitch;
    bool tie_to_next = false;
    bool tie_from_prev = false;
    NoteAttrs attrs;

    bool operator==(const PhraseNote &) const = default;
};

struct PhraseGrace {
    GraceKind kind = GraceKind::Appoggiatura;
    Fraction written_duration;
    loia::Vec<PhraseNote> notes; // Grace notes take attributes, never ties.

    bool operator==(const PhraseGrace &) const = default;
};

struct PhraseEvent {
    Fraction written_duration;
    loia::Vec<PhraseNote> notes; // An empty chord enters a rest.
    loia::Vec<PhraseGrace> before;
    loia::Vec<PhraseGrace> after;
    loia::Optional<Fraction> expected_elapsed;

    bool operator==(const PhraseEvent &) const = default;
};

// Shared immutable subgroups keep phrases copyable. Each group occupies
// its written span in the enclosing tuplet's time.
struct TupletGroup;
using TupletMember = loia::Variant<PhraseEvent, loia::Arc<const TupletGroup>>;

struct TupletGroup {
    loia::i32 actual = 3;
    loia::i32 normal = 2;
    loia::Vec<TupletMember> members;

    // Compares nested groups by value.
    bool operator==(const TupletGroup &other) const noexcept;
};

struct BarCheck {
    bool operator==(const BarCheck &) const = default;
};

// Advance to an onset in the current measure without writing over the gap.
struct OffsetSeek {
    Fraction offset;

    bool operator==(const OffsetSeek &) const = default;
};

// A measure-repeat symbol that stands for `count` preceding measures and fills
// its own. It is read and printed; writing one returns Unsupported.
struct MeasureRepeat {
    loia::i32 count = 1;

    bool operator==(const MeasureRepeat &) const = default;
};

using PhraseItem = loia::Variant<PhraseEvent, TupletGroup, BarCheck, OffsetSeek, MeasureRepeat>;

struct PhraseLane {
    Position start;
    PitchDomain domain = PitchDomain::Concert;
    loia::Vec<PhraseItem> items;
};

struct Phrase {
    ScoreSel score;
    loia::Vec<PhraseLane> lanes;
    loia::Vec<Mark> markings; // Added after the lanes, anchored as AddMark anchors them.
};

} // namespace engrave
