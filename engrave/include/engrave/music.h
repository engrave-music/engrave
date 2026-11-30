#pragma once

#include <variant>

#include <base/optional.h>
#include <base/string.h>
#include <base/traits.h>
#include <base/vec.h>

#include <engrave/handle.h>
#include <engrave/ops/notes.h>
#include <engrave/query.h>
#include <engrave/value.h>

namespace engrave {

enum class StepName { C, D, E, F, G, A, B };

struct SpelledPitch {
    StepName step = StepName::C;
    int alter = 0;
    int octave = 4;
};

struct PitchedNote {
    int midi = 0;
    SpelledPitch concert;
    SpelledPitch written;
};

struct DrumNote {
    int key = 0;
    base::Optional<base::String> kit_name;
};

struct TieLink {
    ElementId tie;
    base::Optional<ElementId> other_note;
};

struct NoteMusic {
    ElementId id;
    std::variant<PitchedNote, DrumNote> pitch;
    base::Optional<TieLink> incoming;
    base::Optional<TieLink> outgoing;
};

struct GraceMusic {
    ElementId chord;
    GraceKind kind;
    Fraction written_duration;
    base::Vec<NoteMusic> notes;
};

struct RestMusic {
    bool measure_rest = false;
    // A measure-repeat symbol refers to this many preceding measures.
    base::Optional<int> measure_repeat_count;
};

struct ChordMusic {
    base::Vec<NoteMusic> notes;
    base::Vec<GraceMusic> before;
    base::Vec<GraceMusic> after;
};

struct MusicEvent {
    ElementId id;
    Fraction offset; // From the start of the measure.
    Fraction written_duration;
    Fraction elapsed_duration;
    base::Vec<ElementId> tuplet_path; // Outermost group first.
    std::variant<RestMusic, ChordMusic> body;
};

struct VoiceEvents {
    int staff = 0;
    int voice = 0;
    base::Vec<MusicEvent> events;
};

struct StaffContext {
    int staff = 0;
    base::String part_name;
    base::String instrument_id;
    Fraction time_sig;
    int key = 0;
    Transposition transpose;
    bool uses_drumset = false;
    base::String clef;
};

struct Position {
    ElementId measure;
    Fraction offset;
    int staff = 0;                // Zero-based; -1 when the endpoint has no track.
    int voice = 0;                // Zero-based; -1 when the endpoint has no track.
    base::i32 measure_index = -1; // Zero-based in the selected score; -1 when unknown.
};

enum class MarkScope { SYSTEM, INSTRUMENT, STAFF, VOICE };

struct GraceAttachment {
    bool after = false;
    int ordinal = 0;
    base::Optional<ElementId> chord;
};

struct MarkAttachment {
    base::Optional<ElementId> event;
    base::Optional<GraceAttachment> grace;
};

struct DynamicMark {
    base::String value;
    base::Optional<base::String> custom_text;
};

struct FermataMark {
    base::String symbol;
};

struct HarmonyMark {
    base::String text;
};

struct TextMark {
    enum class Kind { EXPRESSION, STAFF, SYSTEM, REHEARSAL };
    Kind kind = Kind::EXPRESSION;
    base::String text;
};

struct ArticulationMark {
    base::String symbol;
    bool ornament = false;
};

struct LyricMark {
    int verse = 0;
    base::String text;
    base::String syllabic;
    base::Optional<Fraction> melisma_ticks;
};

struct ArpeggioMark {
    base::String subtype;
};

struct TremoloMark {
    base::String subtype;
    bool two_chord = false;
    base::Optional<ElementId> end_event;
    base::Optional<Position> end;
};

struct ClefMark {
    base::String clef;
};

struct BarlineMark {
    base::String subtype;
};

using MarkPayload = std::variant<DynamicMark, FermataMark, HarmonyMark, TextMark, ArticulationMark, LyricMark, ArpeggioMark, TremoloMark,
                                 ClefMark, BarlineMark>;

struct MarkMusic {
    base::Optional<ElementId> id;
    Fraction offset;
    MarkScope scope = MarkScope::STAFF;
    int staff = -1; // Anchor staff for instrument-wide markings.
    int voice = -1;
    base::Optional<MarkAttachment> attachment;
    MarkPayload payload;
};

struct MeasureMusic {
    MeasureInfo measure;
    bool repeat_start = false;
    bool repeat_end = false;
    int repeat_count = 2;
    base::Vec<SignatureInfo> signature_changes;
    base::Vec<VoiceEvents> voices;
    base::Vec<MarkMusic> markings;
};

struct TupletMusic {
    ElementId id;
    int actual = 0;
    int normal = 0;
    Fraction base_duration;
};

struct SpanDetail {
    base::Optional<base::String> direction;
    bool niente = false;
    base::Optional<base::String> text;
    base::Optional<base::String> begin_text;
    base::Optional<base::String> continue_text;
    base::Optional<base::String> end_text;
    base::Optional<base::String> begin_hook;
    base::Optional<base::String> end_hook;
};

struct SpanMusic {
    ElementId id;
    base::String type;
    base::Optional<base::String> subtype;
    Position start;
    Position end;
    base::Optional<ElementId> start_element;
    base::Optional<ElementId> end_element;
    base::Optional<SpanDetail> detail;
};

struct VoltaMusic {
    SpanMusic span;
    base::Vec<int> endings;
    bool closed = true;
};

struct MusicWindow {
    ScoreSel score;
    base::u64 revision = 0;
    base::Vec<StaffContext> staves;
    base::Vec<MeasureMusic> measures;
    base::Vec<TupletMusic> tuplets;
    base::Vec<SpanMusic> spanners;
    base::Vec<VoltaMusic> voltas;
};

struct MusicRange {
    ScoreSel score;
    int first_measure = 0;
    int measure_count = 1;
    base::Vec<int> staves;           // Empty selects all staves.
    base::Vec<int> voices;           // Empty selects all voices.
    bool clamp_to_score_end = false; // Shorten the count if the starting bar exists but fewer bars remain.
};

// NOLINTNEXTLINE(readability-identifier-naming) -- Preserve the public PitchDomain spelling.
enum class PitchDomain { Concert, Written };

using EntryPitch = std::variant<SpelledPitch, DrumKey>;

struct PhraseGrace {
    GraceKind kind;
    Fraction written_duration;
    base::Vec<EntryPitch> notes;
};

struct PhraseNote {
    EntryPitch pitch;
    bool tie_to_next = false;
};

struct PhraseEvent {
    Fraction written_duration;
    base::Vec<PhraseNote> notes; // An empty chord enters a rest.
    base::Vec<PhraseGrace> before;
    base::Vec<PhraseGrace> after;
};

struct TupletGroup {
    int actual = 3;
    int normal = 2;
    base::Vec<PhraseEvent> members;
};

struct BarCheck {};

using PhraseItem = std::variant<PhraseEvent, TupletGroup, BarCheck>;

struct PhraseLane {
    Position start;
    PitchDomain domain = PitchDomain::Concert;
    base::Vec<PhraseItem> items;
};

struct Phrase {
    ScoreSel score;
    base::Vec<PhraseLane> lanes;
};

} // namespace engrave
