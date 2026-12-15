export module engrave:music;

import :handle;
import :ops;
import :query;
import :value;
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

struct NoteMusic {
    ElementId id;
    loia::Variant<PitchedNote, DrumNote> pitch;
    loia::Optional<TieLink> incoming;
    loia::Optional<TieLink> outgoing;
    bool ghost = false;
    bool dead = false;
    loia::Optional<loia::String> head;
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
};

enum struct MarkScope { SYSTEM, INSTRUMENT, STAFF, VOICE };

struct GraceAttachment {
    bool after = false;
    loia::i32 ordinal = 0;
    loia::Optional<ElementId> chord;
};

struct MarkAttachment {
    loia::Optional<ElementId> event;
    loia::Optional<GraceAttachment> grace;
};

struct DynamicMark {
    loia::String value;
    loia::Optional<loia::String> custom_text;
};

struct FermataMark {
    loia::String symbol;
};

struct HarmonyMark {
    loia::String text;
};

struct TextMark {
    enum struct Kind { EXPRESSION, STAFF, SYSTEM, REHEARSAL };
    Kind kind = Kind::EXPRESSION;
    loia::String text;
};

struct ArticulationMark {
    loia::String symbol;
    bool ornament = false;
};

struct LyricMark {
    loia::i32 verse = 0;
    loia::String text;
    loia::String syllabic;
    loia::Optional<Fraction> melisma_ticks;
};

struct ArpeggioMark {
    loia::String subtype;
};

struct TremoloMark {
    loia::String subtype;
    bool two_chord = false;
    loia::Optional<ElementId> end_event;
    loia::Optional<Position> end;
};

struct ClefMark {
    loia::String clef;
};

struct BarlineMark {
    loia::String subtype;
};

using MarkPayload = loia::Variant<DynamicMark, FermataMark, HarmonyMark, TextMark, ArticulationMark, LyricMark, ArpeggioMark, TremoloMark,
                                  ClefMark, BarlineMark>;

struct MarkMusic {
    loia::Optional<ElementId> id;
    Fraction offset;
    MarkScope scope = MarkScope::STAFF;
    loia::i32 staff = -1; // Anchor staff for instrument-wide markings.
    loia::i32 voice = -1;
    loia::Optional<MarkAttachment> attachment;
    MarkPayload payload;
};

struct MeasureMusic {
    MeasureInfo measure;
    bool repeat_start = false;
    bool repeat_end = false;
    loia::i32 repeat_count = 1;
    loia::Vec<SignatureInfo> signature_changes;
    loia::Vec<VoiceEvents> voices;
    loia::Vec<MarkMusic> markings;
    loia::Optional<loia::String> layout_break;
};

struct TupletMusic {
    ElementId id;
    loia::i32 actual = 0;
    loia::i32 normal = 0;
    Fraction base_duration;
};

struct SpanDetail {
    loia::Optional<loia::String> direction;
    bool niente = false;
    loia::Optional<loia::String> text;
    loia::Optional<loia::String> begin_text;
    loia::Optional<loia::String> continue_text;
    loia::Optional<loia::String> end_text;
    loia::Optional<loia::String> begin_hook;
    loia::Optional<loia::String> end_hook;
};

struct SpanMusic {
    ElementId id;
    loia::String type;
    loia::Optional<loia::String> subtype;
    Position start;
    Position end;
    loia::Optional<ElementId> start_element;
    loia::Optional<ElementId> end_element;
    loia::Optional<SpanDetail> detail;
};

struct VoltaMusic {
    SpanMusic span;
    loia::Vec<loia::i32> endings;
    bool closed = true;
};

struct MusicWindow {
    ScoreSel score;
    loia::u64 revision = 0;
    loia::Vec<StaffContext> staves;
    loia::Vec<MeasureMusic> measures;
    loia::Vec<TupletMusic> tuplets;
    loia::Vec<SpanMusic> spanners;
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

struct PhraseGrace {
    GraceKind kind = GraceKind::Appoggiatura;
    Fraction written_duration;
    loia::Vec<EntryPitch> notes;
};

struct PhraseNote {
    EntryPitch pitch;
    bool tie_to_next = false;
    bool tie_from_prev = false;
};

struct PhraseEvent {
    Fraction written_duration;
    loia::Vec<PhraseNote> notes; // An empty chord enters a rest.
    loia::Vec<PhraseGrace> before;
    loia::Vec<PhraseGrace> after;
    loia::Optional<Fraction> expected_elapsed;
};

// Shared immutable subgroups keep phrases copyable. Each group occupies
// its written span in the enclosing tuplet's time.
struct TupletGroup;
using TupletMember = loia::Variant<PhraseEvent, loia::Arc<const TupletGroup>>;

struct TupletGroup {
    loia::i32 actual = 3;
    loia::i32 normal = 2;
    loia::Vec<TupletMember> members;
};

struct BarCheck {};

// Advance to an onset in the current measure without writing over the gap.
struct OffsetSeek {
    Fraction offset;
};

using PhraseItem = loia::Variant<PhraseEvent, TupletGroup, BarCheck, OffsetSeek>;

struct PhraseLane {
    Position start;
    PitchDomain domain = PitchDomain::Concert;
    loia::Vec<PhraseItem> items;
};

struct Phrase {
    ScoreSel score;
    loia::Vec<PhraseLane> lanes;
    loia::Vec<AddMarking> markings;
};

} // namespace engrave
