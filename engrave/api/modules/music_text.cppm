export module engrave:music_text;

import :handle;
import :music;
import :value;
import loia.containers.seq;
import loia.core;
import loia.text;

namespace engrave::detail {

// Formatting the value reproduces the text, so "01", "+1" and "-0" are refused.
template <class T>
inline loia::Optional<T> canonical_decimal(loia::StrView text) {
    const auto value = loia::from_chars<T>(text);
    if (!value || loia::format("{}", *value) != text) return loia::nullopt;
    return *value;
}

} // namespace engrave::detail

export namespace engrave {

// ---------------------------------------------------------------------------
// Tokens
// ---------------------------------------------------------------------------
//
// Defined here, so a tool that only describes the grammar needs no engine.

// Why a token is refused, worded for "<reason>; expected <expected>".
struct TokenError {
    loia::StrView reason;
    loia::StrView expected;
};

// "0", or a canonical numerator over a canonical positive denominator: "3/8".
// Canonical decimals reproduce their text, so "01", "+1" and "-0" are refused.
inline loia::Optional<Fraction> parse_fraction(loia::StrView text) {
    if (text == "0") return Fraction{0, 1};
    const auto slash = text.find('/');
    if (!slash) return loia::nullopt;
    const auto num = detail::canonical_decimal<loia::i64>(text.substr(0, *slash));
    const auto den = detail::canonical_decimal<loia::i64>(text.substr(*slash + 1));
    if (!num || !den || *den <= 0) return loia::nullopt;
    return Fraction{*num, *den};
}

// Reduced, with "0" for zero. Unreduced keeps written terms such as a 6/8 time signature.
inline loia::String format_fraction(Fraction value, bool reduce = true) {
    if (reduce) {
        if (!value.num) return "0";
        const auto divisor = loia::gcd(value.num, value.den);
        value.num /= divisor;
        value.den /= divisor;
    }
    return loia::format("{}/{}", value.num, value.den);
}

// A letter from A to G, up to three # or b, and an octave from -2 to 10: Eb4, C###4, A-1.
inline loia::Expected<SpelledPitch, TokenError> parse_spelled_pitch(loia::StrView token) {
    constexpr loia::StrView names = "CDEFGAB";
    const auto step = token.empty() ? loia::nullopt : names.find(token.front());
    if (!step) return loia::Unexpected(TokenError{"invalid pitch", "a spelled pitch such as Eb4"});
    auto spelling = token.substr(1);
    loia::i32 alter = 0;
    if (spelling.starts_with('#') || spelling.starts_with('b')) {
        const char accidental = spelling.front();
        while (spelling.starts_with(accidental)) {
            alter += accidental == '#' ? 1 : -1;
            spelling.remove_prefix(1);
        }
    }
    const auto octave = detail::canonical_decimal<loia::i32>(spelling);
    if (!octave) {
        return loia::Unexpected(TokenError{"invalid octave", "a canonical decimal integer after the pitch letter and accidentals"});
    }
    if (alter < -3 || alter > 3 || *octave < -2 || *octave > 10) {
        return loia::Unexpected(TokenError{"invalid pitch", "at most three sharps or flats and an octave from -2 to 10"});
    }
    return SpelledPitch{static_cast<StepName>(*step), alter, *octave};
}

inline loia::String format_spelled_pitch(SpelledPitch pitch) {
    loia::String out = loia::String::repeated("CDEFGAB"[static_cast<int>(pitch.step)], 1);
    out.append_repeated(pitch.alter < 0 ? 'b' : '#', static_cast<loia::usize>(pitch.alter < 0 ? -pitch.alter : pitch.alter));
    loia::format_to(out, "{}", pitch.octave);
    return out;
}

// "d" and a canonical decimal drum key from 0 to 127: d36.
inline loia::Expected<DrumKey, TokenError> parse_drum_key(loia::StrView token) {
    const auto key = token.starts_with('d') ? detail::canonical_decimal<loia::i32>(token.substr(1)) : loia::nullopt;
    if (!key || *key < 0 || *key > 127) {
        return loia::Unexpected(TokenError{"invalid drum key", "a canonical decimal integer from d0 to d127"});
    }
    return DrumKey{*key};
}

// Grace kinds in the order the phrase grammar documents them.
inline constexpr loia::Array<loia::Pair<loia::StrView, GraceKind>, 8> grace_kind_tokens{{
    {"acciac", GraceKind::Acciaccatura},
    {"appog", GraceKind::Appoggiatura},
    {"grace4", GraceKind::Grace4},
    {"grace16", GraceKind::Grace16},
    {"grace32", GraceKind::Grace32},
    {"after8", GraceKind::Grace8After},
    {"after16", GraceKind::Grace16After},
    {"after32", GraceKind::Grace32After},
}};

constexpr loia::Optional<GraceKind> parse_grace_kind(loia::StrView token) noexcept {
    for (const auto &[name, kind] : grace_kind_tokens)
        if (name == token) return kind;
    return loia::nullopt;
}

constexpr loia::StrView grace_kind_token(GraceKind kind) noexcept {
    for (const auto &[name, entry] : grace_kind_tokens)
        if (entry == kind) return name;
    return {};
}

// Whether NoteAttrs::head accepts the token.
bool is_notehead_token(loia::StrView token);

// ---------------------------------------------------------------------------
// Phrase text
// ---------------------------------------------------------------------------
//
//   phrase := item*
//   item   := event | tuplet | '|' | '@' FRACTION
//   tuplet := INT ':' INT '(' (event | tuplet)+ ')'
//   event  := grace* chord (':' duration)? '~'? after* ('(' 'elapsed=' FRACTION ')')?
//   chord  := note | '[' note+ ']' '~'? | rest
//   note   := '~'? pitch attr* '~'?
//   attr   := '(' ('ghost' | 'dead' | 'head=' NAME) ')'
//   rest   := 'r' | 'repeat' '(' INT ')'
//   grace  := KIND '(' chord (':' duration)? ')'
//
// A pitch is a spelled pitch (Eb4) or a drum key (d36). A duration is w, h, q, e,
// s, 32 or 64 with up to two dots, or a fraction of a whole note; an event without
// one is a quarter and a grace takes the value its kind implies. '~' before a note
// ties it from the previous event and '~' after it to the next; attributes follow
// their pitch without a space. '|' checks a barline and '@' seeks an offset in the
// current measure. repeat(N) is a measure-repeat symbol: a top-level item whose
// duration, when given, is checked and dropped.

struct PhraseTextError {
    enum struct Kind {
        SYNTAX,
        VOICE_PREFIX,   // a window's "s1v2" lane label
        REPEAT_BARLINE, // a window's ":|" bar decoration
        MEASURE_REPEAT, // repeat(N) inside a tuplet, or malformed
    };
    Kind kind = Kind::SYNTAX;
    loia::usize item = 0;               // zero-based top-level item
    loia::Optional<loia::usize> member; // zero-based member of the innermost tuplet
    loia::String token;                 // the offending token; empty at the end of the text
    loia::StrView reason;
    loia::String expected; // empty when the reason says it all
};

loia::Expected<loia::Vec<PhraseItem>, PhraseTextError> parse_phrase(loia::StrView text);
// Canonical text: fraction durations, attributes and ties on each note. Parsing it
// returns the items it was printed from.
loia::String print_phrase(loia::Span<const PhraseItem> items);

// A lane per staff and voice for each run of bars the voice fills: a bar check after
// each bar, an offset seek across each gap inside one, nested tuplets rebuilt, and
// both ends of every tie marked. A bar the voice skips or leaves short ends the lane
// and the next event starts another. Lanes spell written pitch, so the window's
// lines, an ottava among them, can be added after the notes.
loia::Vec<PhraseLane> to_phrase(const MusicWindow &window);

// ---------------------------------------------------------------------------
// Window text
// ---------------------------------------------------------------------------

enum struct ReadPitchMode : loia::u8 { CONCERT, WRITTEN, BOTH };

struct WindowPrintOptions {
    bool ids = false;          // tag bars, events, notes, ties, tuplets and marks with "#<id>"
    loia::usize max_bytes = 0; // 0 prints the whole window
    ReadPitchMode pitch_mode = ReadPitchMode::CONCERT;
};

struct WindowText {
    loia::String text;
    loia::Optional<loia::i32> next_measure; // zero-based index of the first bar left out
};

struct MusicReadPage {
    MusicWindow window;
    WindowText text;
};

// The window as text: a line per staff, then per bar its header, its marks and a
// phrase line per voice, then the lines and voltas that start in a printed bar.
// Under a byte budget the text stops on a bar boundary; the first bar is always
// printed, so a caller that continues at next_measure makes progress.
WindowText print_window(const MusicWindow &window, const WindowPrintOptions &options = {});

// ---------------------------------------------------------------------------
// Mark vocabulary
// ---------------------------------------------------------------------------

struct MarkAlias {
    loia::StrView alias;
    loia::StrView token;
};

enum struct MarkFieldKind : loia::u8 { TEXT, TOKEN, SYMBOL, DYNAMIC, CLEF, HOOK, BOOL, VERSE, FRACTION };
enum struct MarkAnchorMode : loia::u8 { POINT, LINE, TREMOLO };

struct MarkFieldSpec {
    loia::StrView name; // "value", "symbol", "subtype", "kind", "text", ...
    MarkFieldKind kind;
    loia::Span<const loia::StrView> tokens; // closed vocabulary; empty for text and open sets
    loia::Span<const MarkAlias> aliases;    // accepted spellings of a token
    loia::StrView fallback;                 // what an empty field writes; empty when the field is required or free
    bool shorthand = false;                 // a token or alias may name the whole mark: "mf", "staccato", "crescendo"
};

struct MarkKindSpec {
    loia::StrView kind;    // "dynamic", "hairpin", ...
    loia::StrView element; // the element type the kind creates; empty when a field chooses it
    MarkAnchorMode anchor_mode;
    bool writable = true; // AddMark creates it
    bool scoped = false;  // written with Mark::scope (a text only as an expression)
    loia::Span<const MarkFieldSpec> fields;
    bool line = anchor_mode == MarkAnchorMode::LINE;
};

} // namespace engrave

namespace engrave::detail {

using Token = loia::StrView;

// A list that mirrors an engine enum keeps the enum's order, so an index is the enum value.
inline constexpr Token dynamic_values[] = {
    "other-dynamics", "pppppp", "ppppp",  "pppp", "ppp", "pp", "p",   "mp",  "mf",   "f",    "ff",    "fff",
    "ffff",           "fffff",  "ffffff", "fp",   "pf",  "sf", "sfz", "sff", "sffz", "sfff", "sfffz", "sfp",
    "sfpp",           "rfz",    "rf",     "fz",   "m",   "r",  "s",   "z",   "n"};
inline constexpr Token clefs[] = {"G",     "G15mb", "G8vb", "G8va",  "G15ma",      "G8vbo",   "G8vbp",   "G1",      "C1",      "C2",
                                  "C3",    "C4",    "C5",   "C_19C", "C1_F18C",    "C3_F18C", "C4_F18C", "C1_F20C", "C3_F20C", "C4_F20C",
                                  "F",     "F15mb", "F8vb", "F8va",  "F15ma",      "F3",      "F5",      "F_F18C",  "F_19C",   "PERC",
                                  "PERC2", "TAB",   "TAB4", "TAB2",  "TAB4_SERIF", "C4_8VB",  "G8vbc"};
inline constexpr Token hairpin_subtypes[] = {"crescendo", "diminuendo", "crescendo_line", "diminuendo_line"};
inline constexpr Token text_kinds[] = {"expression", "staff_text", "system_text", "rehearsal_mark"};
inline constexpr Token syllabics[] = {"single", "begin", "end", "middle"};
inline constexpr Token arpeggio_subtypes[] = {"normal", "up", "down", "bracket", "up_straight", "down_straight"};
inline constexpr Token tremolo_subtypes[] = {"r8", "r16", "r32", "r64", "r128", "r256", "buzzroll",
                                             "c8", "c16", "c32", "c64", "c128", "c256"};
inline constexpr Token barline_subtypes[] = {"normal", "double", "dashed", "end", "dotted", "reverse-end", "heavy", "double-heavy"};
inline constexpr Token slur_directions[] = {"up", "down"};
inline constexpr Token glissando_subtypes[] = {"straight", "wavy"};
inline constexpr Token trill_subtypes[] = {"trill", "upprall", "downprall", "prallprall"};
inline constexpr Token ottava_subtypes[] = {"8va", "8vb", "15ma", "15mb", "22ma", "22mb"};
inline constexpr Token hooks[] = {"hook_90", "hook_45", "hook_90t", "arrow", "arrow_filled", "rosette"};

inline constexpr MarkAlias articulation_aliases[] = {{"staccato", "articStaccatoAbove"}, {"staccatissimo", "articStaccatissimoAbove"},
                                                     {"accent", "articAccentAbove"},     {"tenuto", "articTenutoAbove"},
                                                     {"marcato", "articMarcatoAbove"},   {"portato", "articTenutoStaccatoAbove"},
                                                     {"upbow", "stringsUpBow"},          {"downbow", "stringsDownBow"},
                                                     {"harmonic", "stringsHarmonic"},    {"snap_pizzicato", "pluckedSnapPizzicatoAbove"}};
inline constexpr MarkAlias ornament_aliases[] = {{"trill", "ornamentTrill"},
                                                 {"mordent", "ornamentMordent"},
                                                 {"prall", "ornamentShortTrill"},
                                                 {"turn", "ornamentTurn"},
                                                 {"inverted_turn", "ornamentTurnInverted"},
                                                 {"schleifer", "ornamentSchleifer"}};
inline constexpr MarkAlias fermata_aliases[] = {{"fermata", "fermataAbove"},
                                                {"short", "fermataShortAbove"},
                                                {"long", "fermataLongAbove"},
                                                {"very_short", "fermataVeryShortAbove"},
                                                {"very_long", "fermataVeryLongAbove"}};
inline constexpr MarkAlias barline_aliases[] = {{"final", "end"}, {"reverse_end", "reverse-end"}, {"double_heavy", "double-heavy"}};

inline constexpr MarkFieldSpec text_field[] = {{"text", MarkFieldKind::TEXT}};
inline constexpr MarkFieldSpec dynamic_fields[] = {{"value", MarkFieldKind::DYNAMIC, dynamic_values, {}, {}, true},
                                                   {"custom_text", MarkFieldKind::TEXT}};
inline constexpr MarkFieldSpec hairpin_fields[] = {{"subtype", MarkFieldKind::TOKEN, hairpin_subtypes, {}, "crescendo", true},
                                                   {"niente", MarkFieldKind::BOOL},
                                                   {"begin_text", MarkFieldKind::TEXT},
                                                   {"continue_text", MarkFieldKind::TEXT}};
inline constexpr MarkFieldSpec text_fields[] = {{"kind", MarkFieldKind::TOKEN, text_kinds, {}, "staff_text", true},
                                                {"text", MarkFieldKind::TEXT}};
inline constexpr MarkFieldSpec articulation_fields[] = {{"symbol", MarkFieldKind::SYMBOL, {}, articulation_aliases, {}, true}};
inline constexpr MarkFieldSpec ornament_fields[] = {{"symbol", MarkFieldKind::SYMBOL, {}, ornament_aliases, {}, true}};
inline constexpr MarkFieldSpec fermata_fields[] = {{"symbol", MarkFieldKind::SYMBOL, {}, fermata_aliases, "fermataAbove"}};
inline constexpr MarkFieldSpec lyric_fields[] = {{"text", MarkFieldKind::TEXT},
                                                 {"verse", MarkFieldKind::VERSE},
                                                 {"syllabic", MarkFieldKind::TOKEN, syllabics, {}, "single"},
                                                 {"melisma_ticks", MarkFieldKind::FRACTION}};
inline constexpr MarkFieldSpec arpeggio_fields[] = {{"subtype", MarkFieldKind::TOKEN, arpeggio_subtypes, {}, "normal"}};
inline constexpr MarkFieldSpec tremolo_fields[] = {{"subtype", MarkFieldKind::TOKEN, tremolo_subtypes}};
inline constexpr MarkFieldSpec clef_fields[] = {{"clef", MarkFieldKind::CLEF, clefs}};
inline constexpr MarkFieldSpec barline_fields[] = {{"subtype", MarkFieldKind::TOKEN, barline_subtypes, barline_aliases, "normal"}};
inline constexpr MarkFieldSpec slur_fields[] = {{"direction", MarkFieldKind::TOKEN, slur_directions}};
inline constexpr MarkFieldSpec glissando_fields[] = {{"subtype", MarkFieldKind::TOKEN, glissando_subtypes, {}, "straight"},
                                                     {"text", MarkFieldKind::TEXT}};
inline constexpr MarkFieldSpec trill_fields[] = {{"subtype", MarkFieldKind::TOKEN, trill_subtypes, {}, "trill"}};
inline constexpr MarkFieldSpec ottava_fields[] = {{"subtype", MarkFieldKind::TOKEN, ottava_subtypes, {}, "8va"},
                                                  {"begin_text", MarkFieldKind::TEXT},
                                                  {"continue_text", MarkFieldKind::TEXT},
                                                  {"end_text", MarkFieldKind::TEXT}};
inline constexpr MarkFieldSpec line_text_fields[] = {{"begin_text", MarkFieldKind::TEXT},
                                                     {"continue_text", MarkFieldKind::TEXT},
                                                     {"end_text", MarkFieldKind::TEXT},
                                                     {"begin_hook", MarkFieldKind::HOOK, hooks},
                                                     {"end_hook", MarkFieldKind::HOOK, hooks}};
inline constexpr MarkFieldSpec other_line_fields[] = {{"type", MarkFieldKind::TEXT}, {"subtype", MarkFieldKind::TOKEN}};

inline constexpr MarkKindSpec mark_kinds[] = {
    {"dynamic", "Dynamic", MarkAnchorMode::POINT, true, true, dynamic_fields},
    {"hairpin", "HairPin", MarkAnchorMode::LINE, true, true, hairpin_fields},
    {"text", {}, MarkAnchorMode::POINT, true, true, text_fields},
    {"articulation", "Articulation", MarkAnchorMode::POINT, true, false, articulation_fields},
    {"ornament", "Ornament", MarkAnchorMode::POINT, true, false, ornament_fields},
    {"fermata", "Fermata", MarkAnchorMode::POINT, true, false, fermata_fields},
    {"harmony", "Harmony", MarkAnchorMode::POINT, true, false, text_field},
    {"lyric", "Lyrics", MarkAnchorMode::POINT, true, false, lyric_fields},
    {"arpeggio", "Arpeggio", MarkAnchorMode::POINT, true, false, arpeggio_fields},
    {"tremolo", {}, MarkAnchorMode::TREMOLO, true, false, tremolo_fields},
    {"clef", "Clef", MarkAnchorMode::POINT, true, false, clef_fields},
    {"barline", "BarLine", MarkAnchorMode::POINT, true, false, barline_fields},
    {"slur", "Slur", MarkAnchorMode::LINE, true, false, slur_fields},
    {"glissando", "Glissando", MarkAnchorMode::LINE, true, false, glissando_fields},
    {"trill", "Trill", MarkAnchorMode::LINE, true, false, trill_fields},
    {"ottava", "Ottava", MarkAnchorMode::LINE, true, false, ottava_fields},
    {"pedal", "Pedal", MarkAnchorMode::LINE, true, false, line_text_fields},
    {"text_line", "TextLine", MarkAnchorMode::LINE, true, false, line_text_fields},
    {"line", {}, MarkAnchorMode::LINE, false, false, other_line_fields},
};

// mark_kinds rows by MarkBody alternative; an ornament takes the row after an articulation's.
inline constexpr loia::u8 mark_kind_rows[] = {0, 5, 6, 2, 3, 7, 8, 9, 10, 11, 12, 1, 13, 14, 15, 16, 17, 18};
static_assert(sizeof(mark_kind_rows) == loia::variant_size_v<MarkBody>);

} // namespace engrave::detail

export namespace engrave {

// Every mark kind with its fields, tokens and aliases, in the order shorthand is
// resolved. The tables are defined here: a tool that describes them needs no engine.
constexpr loia::Span<const MarkKindSpec> mark_vocabulary() noexcept { return detail::mark_kinds; }

// The kind's canonical token for a token or alias of the field, or nothing.
constexpr loia::Optional<loia::StrView> mark_token(loia::StrView kind, loia::StrView field, loia::StrView token) noexcept {
    for (const auto &spec : detail::mark_kinds) {
        if (spec.kind != kind) continue;
        for (const auto &entry : spec.fields) {
            if (entry.name != field) continue;
            for (const auto &alias : entry.aliases)
                if (alias.alias == token) return alias.token;
            for (const auto known : entry.tokens)
                if (known == token) return known;
        }
    }
    return loia::nullopt;
}

// The vocabulary entry of a mark's kind; an ornament has its own.
inline const MarkKindSpec &mark_kind(const MarkBody &body) noexcept {
    const auto *articulation = loia::get_if<ArticulationMark>(&body);
    return detail::mark_kinds[articulation && articulation->ornament ? 4 : detail::mark_kind_rows[body.index()]];
}

constexpr loia::StrView text_kind_token(TextMark::Kind kind) noexcept { return detail::text_kinds[static_cast<loia::usize>(kind)]; }

constexpr loia::Optional<TextMark::Kind> parse_text_kind(loia::StrView token) noexcept {
    for (loia::usize i = 0; i < sizeof(detail::text_kinds) / sizeof(detail::text_kinds[0]); ++i)
        if (detail::text_kinds[i] == token) return static_cast<TextMark::Kind>(i);
    return loia::nullopt;
}

} // namespace engrave
