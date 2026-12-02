#pragma once

#include <variant>

#include <loia/optional.h>
#include <loia/string.h>
#include <loia/traits.h>
#include <loia/vec.h>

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
    loia::Optional<loia::String> kit_name;
};

struct TieLink {
    ElementId tie;
    loia::Optional<ElementId> other_note;
};

struct NoteMusic {
    ElementId id;
    std::variant<PitchedNote, DrumNote> pitch;
    loia::Optional<TieLink> incoming;
    loia::Optional<TieLink> outgoing;
};

struct GraceMusic {
    ElementId chord;
    GraceKind kind;
    Fraction written_duration;
    loia::Vec<NoteMusic> notes;
};

struct RestMusic {
    bool measure_rest = false;
    // A measure-repeat symbol refers to this many preceding measures.
    loia::Optional<int> measure_repeat_count;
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
    std::variant<RestMusic, ChordMusic> body;
};

struct VoiceEvents {
    int staff = 0;
    int voice = 0;
    loia::Vec<MusicEvent> events;
};

struct StaffContext {
    int staff = 0;
    loia::String part_name;
    loia::String instrument_id;
    Fraction time_sig;
    int key = 0;
    Transposition transpose;
    bool uses_drumset = false;
    loia::String clef;
};

struct Position {
    ElementId measure;
    Fraction offset;
    int staff = 0;                // Zero-based; -1 when the endpoint has no track.
    int voice = 0;                // Zero-based; -1 when the endpoint has no track.
    loia::i32 measure_index = -1; // Zero-based in the selected score; -1 when unknown.
};

enum class MarkScope { SYSTEM, INSTRUMENT, STAFF, VOICE };

struct GraceAttachment {
    bool after = false;
    int ordinal = 0;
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
    enum class Kind { EXPRESSION, STAFF, SYSTEM, REHEARSAL };
    Kind kind = Kind::EXPRESSION;
    loia::String text;
};

struct ArticulationMark {
    loia::String symbol;
    bool ornament = false;
};

struct LyricMark {
    int verse = 0;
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

using MarkPayload = std::variant<DynamicMark, FermataMark, HarmonyMark, TextMark, ArticulationMark, LyricMark, ArpeggioMark, TremoloMark,
                                 ClefMark, BarlineMark>;

struct MarkMusic {
    loia::Optional<ElementId> id;
    Fraction offset;
    MarkScope scope = MarkScope::STAFF;
    int staff = -1; // Anchor staff for instrument-wide markings.
    int voice = -1;
    loia::Optional<MarkAttachment> attachment;
    MarkPayload payload;
};

struct MeasureMusic {
    MeasureInfo measure;
    bool repeat_start = false;
    bool repeat_end = false;
    int repeat_count = 2;
    loia::Vec<SignatureInfo> signature_changes;
    loia::Vec<VoiceEvents> voices;
    loia::Vec<MarkMusic> markings;
};

struct TupletMusic {
    ElementId id;
    int actual = 0;
    int normal = 0;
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
    loia::Vec<int> endings;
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
    int first_measure = 0;
    int measure_count = 1;
    loia::Vec<int> staves;           // Empty selects all staves.
    loia::Vec<int> voices;           // Empty selects all voices.
    bool clamp_to_score_end = false; // Shorten the count if the starting bar exists but fewer bars remain.
};

// NOLINTNEXTLINE(readability-identifier-naming) -- Preserve the public PitchDomain spelling.
enum class PitchDomain { Concert, Written };

using EntryPitch = std::variant<SpelledPitch, DrumKey>;

struct PhraseGrace {
    GraceKind kind;
    Fraction written_duration;
    loia::Vec<EntryPitch> notes;
};

struct PhraseNote {
    EntryPitch pitch;
    bool tie_to_next = false;
};

struct PhraseEvent {
    Fraction written_duration;
    loia::Vec<PhraseNote> notes; // An empty chord enters a rest.
    loia::Vec<PhraseGrace> before;
    loia::Vec<PhraseGrace> after;
};

struct TupletGroup {
    int actual = 3;
    int normal = 2;
    loia::Vec<PhraseEvent> members;
};

struct BarCheck {};

using PhraseItem = std::variant<PhraseEvent, TupletGroup, BarCheck>;

struct PhraseLane {
    Position start;
    PitchDomain domain = PitchDomain::Concert;
    loia::Vec<PhraseItem> items;
};

struct Phrase {
    ScoreSel score;
    loia::Vec<PhraseLane> lanes;
};

} // namespace engrave
