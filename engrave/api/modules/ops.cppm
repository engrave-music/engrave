export module engrave:ops;

import :audio;
import :handle;
import :music;
import :value;
import loia.containers.seq;
import loia.core;
import loia.text;

export namespace engrave {

// ---------------------------------------------------------------------------
// Property and style operations
// ---------------------------------------------------------------------------

// Sets one property of an element. property is the catalogue's name
// (PropInfo::name) and must be settable on the element's type; value must have
// the property's kind. Propagation to linked copies depends on the property and
// link state; a styled property stops following its style.
struct SetProperty {
    Ref target;
    loia::String property;
    Value value;
};

// Returns a property to its default: the style's value for a styled property,
// which then follows the style again.
struct ResetProperty {
    Ref target;
    loia::String property;
};

// Sets a style of the master score or of one excerpt. style is the style's
// name (StyleInfo::name) and value must have its kind.
struct SetStyle {
    loia::Optional<ScoreSel> score; // unset inherits the batch scope, or the master for an unscoped batch
    loia::String style;
    Value value;
};

using PropertyOps = loia::Tuple<SetProperty, ResetProperty, SetStyle>;

// ---------------------------------------------------------------------------
// Note, chord, grace, and percussion operations
// ---------------------------------------------------------------------------

// Enters a chord, or a rest when there are no pitches, on the pitched staff and
// voice named by a RelativePosition or ChordRest SegmentAddress. It is the
// engine's note entry: what already holds the position is shortened or filled up with
// rests, a duration that reaches past a barline is split there and tied, and a rest is
// entered the same way. The operation reports the chord or rest first among what it
// created (for an OpRef of a later operation), then its notes in input order.
// Any continuation pieces follow in score order, each with its own notes.
enum struct TupletSetup : loia::u8 { None, RestOnset, ChordOnset };

struct EnterNotes {
    EditAddress at;
    Fraction duration; // of a whole note, e.g. {1, 4} for a quarter
    loia::Vec<Pitch> pitches;
    PitchDomain pitch_mode = PitchDomain::Concert;
    bool replace_graces = false; // Phrase entry supplies the entire grace sequence.
    loia::Vec<NoteAttrs> attrs;  // Empty, or one per pitch; continuation pieces carry them too.
    TupletSetup tuplet_setup = TupletSetup::None;
    bool carry_rest_attachments = false;
};

struct GraceEntry {
    GraceKind kind = GraceKind::Appoggiatura;
    Fraction written_duration;
    loia::Vec<Pitch> pitches;
    loia::Vec<NoteAttrs> attrs; // Empty, or one per pitch.
};

// Adds a grace chord to a principal chord. Before- and after-graces play in
// insertion order on their respective side. The result lists the new chord, then its notes.
struct AddGraceChord {
    Ref principal;
    GraceEntry grace;
    // For an after-grace on a held event, anchor to the piece ending at this score tick.
    loia::Optional<Fraction> event_end;
    PitchDomain pitch_mode = PitchDomain::Concert;
};

// An empty key list enters rests. Notes stay in the requested voice and in one
// measure and tuplet. The first key determines the single stem direction of the chord.
struct EnterDrums {
    EntryAddress at;
    Fraction duration;
    loia::Vec<DrumKey> keys;
    bool replace_graces = false;
    loia::Vec<NoteAttrs> attrs; // Empty, or one per key.
    TupletSetup tuplet_setup = TupletSetup::None;
    bool carry_rest_attachments = false;
};

// Sets the pitch and the spelling of a note through the engine's own pitch change,
// which reaches the note's linked copies in the other scores. A tied note changes on
// its own, as it does when the score's pitch keys move it, and a note of a tablature
// or of a drum set keeps its pitch: those are set with their fret, string or drum.
struct SetPitch {
    Ref note;
    loia::i32 pitch = 0;
    loia::Optional<loia::i32> tpc;
    loia::Optional<SpelledPitch> spelled;
    PitchDomain pitch_mode = PitchDomain::Concert;
};

// Changes the length of a chord or of a rest: the freed time is filled with rests, and
// a longer length is split at the barlines and tied.
struct SetDuration {
    Ref chord_rest;
    Fraction duration;
};

// Removes an element the way Delete does in the score. What can be removed is the
// engine's decision: a chord becomes a rest of its length, one note of a chord goes
// alone. First-voice and tuplet rests are rejected. Other rests become gaps.
struct Remove {
    Ref target;
};

using NoteOps = loia::Tuple<EnterNotes, SetPitch, SetDuration, Remove, AddGraceChord, EnterDrums>;

// ---------------------------------------------------------------------------
// Measure, signature, clef, and layout break operations
// ---------------------------------------------------------------------------

// Inserts measures or frames, before `before` or at the end of the score.  A measure
// goes into every score of the document, a frame into the master only.  Every
// inserted element is created in order, so OpRef{op, 0} is the first one.
struct InsertMeasures {
    loia::Optional<Ref> before;    // unset: after the last measure or frame
    loia::i32 count = 0;           // at least one
    loia::String kind = "Measure"; // "Measure", "VBox", "HBox", "TBox" or "FBox"
};

// Removes the measures from `first` to `last`, both included, and replaces their time
// signature after the range the way the engine's own measure deletion does.  Frames
// between the two go as well.
struct RemoveMeasures {
    Ref first, last; // both measures of one score, in score order
};

// Sets the time signature that starts at `measure` and holds until the next one.
// The measures of that range are rewritten, so their ids may be replaced.
struct SetTimeSig {
    Ref measure;
    Fraction sig; // numerator and denominator, both positive
};

// Resize a bar without changing the nominal meter and exclude it from numbering.
struct SetPickup {
    Fraction duration;
    Ref measure = MeasureIndex{0};
};

// Sets the key signature at `measure`: on one staff, or on every staff of the score
// when `staff` is unset.  Linked staves follow.
struct SetKeySig {
    Ref measure;
    loia::i32 key = 0;         // accidentals, -7 (flats) to 7 (sharps)
    loia::Optional<Ref> staff; // unset: every staff
};

// Puts a clef before the element at `at`: a staff and voice select it within the
// segment.  Every staff the engine links to that one follows, since a clef belongs to
// a staff and not to a voice.  A clef at the start of a measure that has one before it
// goes at the end of that measure, as it does when it is dropped there in the editor.
struct InsertClef {
    EditAddress at;
    loia::String clef; // a clef type token: "G", "F", "C3", "PERC", ...
};

// Turns one layout break of a measure or frame on or off: "line", "page", "section"
// or "nobreak".  A break the new one replaces is turned off, as the editor does.  A
// break set on a master measure stays in the master; a part keeps its own, so a break
// for a part is set on the part's measure.
struct SetLayoutBreak {
    Ref measure;
    loia::String kind;
    bool on = false;
};

// Unset fields retain their values. A count of two restores the default pass count.
struct SetRepeatBarlines {
    Ref measure;
    loia::Optional<bool> start;
    loia::Optional<bool> end;
    loia::Optional<loia::i32> count;
};

using MeasureOps =
    loia::Tuple<InsertMeasures, RemoveMeasures, SetTimeSig, SetPickup, SetKeySig, InsertClef, SetLayoutBreak, SetRepeatBarlines>;

// ---------------------------------------------------------------------------
// Parts, staves, and excerpts operations
// ---------------------------------------------------------------------------

// Adds a part from an instrument template (its id in instruments.xml) to the
// master score, before the part the ref names, or at the end.
struct AddPart {
    loia::String instrument_id;
    loia::Optional<Ref> before;
};

// Removes a part of the master score and its staves. The excerpts that exist for
// the part go with it, and the excerpts that show it next to others lose it. A
// part of an excerpt and a score's last part are refused.
struct RemovePart {
    Ref part;
};

// Appends a staff to a part, and a linked staff to every excerpt that shows it:
// refused for a part an excerpt shows, because the linked staff does not survive a
// save and a reopen.
struct AddStaff {
    Ref part;
};

// Removes a staff, and the staff each excerpt links to it. The last staff of a
// part is refused: it goes with the part.
struct RemoveStaff {
    Ref staff;
};

struct GenerateExcerpts {
    loia::Vec<Ref> parts;
};

using PartOps = loia::Tuple<AddPart, RemovePart, AddStaff, RemoveStaff, GenerateExcerpts>;

// ---------------------------------------------------------------------------
// Spanners, ties, and tuplets operations
// ---------------------------------------------------------------------------

// Adds a spanner of an element type (its name as describe() gives it: "Slur",
// "HairPin", "Pedal", "TextLine", "Ottava", ...) from start to end. A slur spans
// two chords or rests; a spanner the engine anchors to a segment starts at the
// segment of start and ends at the segment of end, on the staff of start, and
// reaches the linked staves the engine copies it to. The values in props are set
// as SetProperty sets them, once the spanner is in the score.
//
// A Glissando joins notes. A single-note chord can stand for its note.
// Ties and voltas have dedicated operations.
struct AddSpanner {
    loia::String type;
    Ref start;
    Ref end;
    loia::Vec<loia::Pair<loia::String, Value>> props;
};

struct MeasureEnd {
    Ref measure;
};

// Places a segment-anchored line through the trailing edge of an authored measure.
struct AddSpannerToBarEnd {
    loia::String type;
    Ref start;
    MeasureEnd end;
    loia::Vec<loia::Pair<loia::String, Value>> props;
};

// The bracket spans both named measures, even when they are the same measure.
struct AddVolta {
    Ref first_measure;
    Ref last_measure;
    loia::Vec<loia::i32> endings;
    bool closed = true;
};

// Ties note to the next note of the same pitch in its voice, and to the tie jump
// points when a repeat lies between them. It changes nothing else: EditRejected
// when the note is already tied, when nothing follows it, or when the note it
// would tie to already has a tie.
//
// The created tie takes a persisted id, so it appears in OpResult::created and
// EditResult::created and can be addressed by id or OpRef.
struct AddTie {
    Ref note;
    // An explicit destination must be a contiguous principal note of the same
    // pitch and track. Existing continuation ties lead to the source piece.
    loia::Optional<Ref> end_note;
};

// Divides every chord or rest from first to last into a tuplet of actual notes in
// the time of normal: both name one voice, and the engine refuses a range that
// crosses a barline or a parent tuplet (EditRejected). The tuplet's number and
// bracket follow the score's style. The chord or rest it starts with is replaced
// by the tuplet's first element, so its id is in the batch's replaced.
struct AddTuplet {
    Ref first;
    Ref last;
    loia::i32 actual = 3;
    loia::i32 normal = 2;
};

using SpannerOps = loia::Tuple<AddSpanner, AddTie, AddTuplet, AddSpannerToBarEnd, AddVolta>;

// ---------------------------------------------------------------------------
// Text and generic add operations
// ---------------------------------------------------------------------------

struct LyricOptions {
    loia::Optional<loia::i32> verse;
    loia::Optional<loia::String> syllabic;
    loia::Optional<Fraction> melisma;
};

// Adds text at the chord or rest named by a RelativePosition or ChordRest SegmentAddress.
// Styles include "staff", "system", "tempo", "rehearsal_mark" and "lyrics_odd" ("lyric") or "lyrics_even".
// Lyrics use the first free verse when omitted. Text is plain Unicode by default; set
// rich = true to supply engine XML markup (<sym>...</sym>, <b>, ...). Must be nonempty to receive a persistent ID.
struct AddText {
    EditAddress at;
    loia::String style;
    loia::String text;
    loia::Optional<LyricOptions> lyric;
    bool rich = false;
};

// One verse across consecutive chord attacks in the starting voice.
// Hyphens divide syllables. Each underscore consumes one additional attack.
struct AddLyrics {
    Ref at;
    loia::Optional<loia::i32> verse;
    loia::String text;
};

struct SetScoreInfo {
    loia::Optional<loia::String> title;
    loia::Optional<loia::String> subtitle;
    loia::Optional<loia::String> composer;
    loia::Optional<loia::String> lyricist;
    loia::Optional<loia::String> copyright;
};

// Adds a structured tempo marking at the chord or rest named by `at`.
struct SetTempo {
    Ref at;
    Fraction beat_unit = {1, 4};       // base beat unit without dots (or dotted fraction when dots == 0)
    loia::u8 dots = 0;                 // 0, 1, or 2 augmentation dots
    loia::Optional<double> bpm;        // beats per minute in beat_unit (with dots)
    loia::Optional<loia::String> text; // optional display text (plain unless rich == true)
    bool rich = false;
    bool follow_text = false;
    loia::Vec<loia::Pair<loia::String, Value>> props; // placement, offset, color and visible
    bool stack = false;                               // true keeps any existing tempo at the onset
};

// Adds the item a type names to the element or position the anchor names.  type and
// props use the descriptions' names (Engine::describe), so a tempo text is "Tempo"
// and a dynamic's kind is "DYNAMIC_TYPE".  Supported (anchor type, child type) pairs
// include articulations, ornaments, arpeggios and single-chord tremolos on a chord,
// and text, dynamics, fermatas and harmony on its segment. Every unsupported
// pair returns InvalidArgument. The operation applies props as SetProperty
// sets them; an articulation needs its "symbol" and a text its "text".
// A Harmony requires nonempty initial text in props.
struct Add {
    Ref anchor;
    loia::String type;
    loia::Vec<loia::Pair<loia::String, Value>> props;
};

// Adds a mark. A point mark sits at mark.start; a line and a two-chord tremolo run
// from mark.start to mark.end. mark.id is not consulted: the created element is the
// operation's first item. Text fields are plain Unicode unless rich is set.
struct AddMark {
    Mark mark;
    // Batch operands a MarkAnchor cannot name, such as an OpRef or a live selector.
    // Each replaces the anchor of the same name; a MeasureIndex end extends a segment
    // line through that measure, and a barline takes its measure or position from start.
    loia::Optional<Ref> start;
    loia::Optional<Ref> end;
    // Catalogue properties set on the created element, as SetProperty sets them.
    loia::Vec<loia::Pair<loia::String, Value>> props;
    bool rich = false;  // Text fields hold engine XML markup.
    bool stack = false; // true stacks instead of replacing an existing singleton mark at the onset
};

using TextOps = loia::Tuple<AddText, Add, AddMark, SetTempo, AddLyrics, SetScoreInfo>;

// ---------------------------------------------------------------------------
// Phrase operations
// ---------------------------------------------------------------------------

// Enters the phrase's lanes, their ties and its markings as one operation of the
// batch. phrase.score must agree with the batch scope when the batch has one. What
// the phrase creates is listed in entry order; a rejection names the lane, the item
// and the tuplet member, or the marking. A phrase that opens its batch is checked
// before anything runs; one that follows other operations is laid out against the
// score they leave, when its turn comes.
struct WritePhrase {
    Phrase phrase;
    bool replace_tuplets = false;
};

using PhraseOps = loia::Tuple<WritePhrase>;

struct SetAudioMix {
    loia::Optional<ScoreSel> score;
    loia::Optional<MixPatch> master;
    loia::Vec<TrackMixPatch> tracks;
    loia::Optional<bool> reverb;
    loia::Optional<double> reverb_send;
};

using AudioOps = loia::Tuple<SetAudioMix>;

// ---------------------------------------------------------------------------
// System locking operations
// ---------------------------------------------------------------------------

struct LockMeasureRange {
    Ref first;
    Ref last;
};

// Locks or unlocks system measure groupings on the selected score.
// Mode::CURRENT_LAYOUT is an explicit geometry operation (it prepares layout to
// read the current system breaks). Mode::EXPLICIT with groups and unlock = true
// never run layout.
struct LockSystems {
    loia::Optional<ScoreSel> score;
    loia::Optional<Ref> first;
    loia::Optional<Ref> last;
    enum struct Mode : loia::u8 { CURRENT_LAYOUT, EXPLICIT } mode = Mode::CURRENT_LAYOUT;
    loia::Vec<LockMeasureRange> groups;
    bool unlock = false;
    bool accept_conflicts = false;
};

using LayoutOps = loia::Tuple<LockSystems>;

} // namespace engrave
