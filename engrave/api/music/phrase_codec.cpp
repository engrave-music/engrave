module engrave;

import loia;

namespace engrave {
namespace {

using loia::StrView;

constexpr loia::i64 max_term = loia::max_value<loia::i32>();

// Phrase positions and durations are nonnegative and keep both terms within the engine's i32 tick arithmetic.
bool phrase_terms(Fraction f) noexcept { return f.num >= 0 && f.num <= max_term && f.den <= max_term; }

loia::Optional<Fraction> phrase_fraction(StrView token) {
    const auto value = parse_fraction(token);
    if (!value || !phrase_terms(*value)) return loia::nullopt;
    return value;
}

int grace_denominator(GraceKind kind) {
    switch (kind) {
        case GraceKind::Grace4: return 4;
        case GraceKind::Grace16:
        case GraceKind::Grace16After: return 16;
        case GraceKind::Grace32:
        case GraceKind::Grace32After: return 32;
        default: return 8;
    }
}

bool is_after_grace(GraceKind kind) {
    return kind == GraceKind::Grace8After || kind == GraceKind::Grace16After || kind == GraceKind::Grace32After;
}

struct Parser {
    template <class T>
    using Parsed = loia::Expected<T, PhraseTextError>;

    explicit Parser(StrView input) : source(input) {}

    Parsed<loia::Vec<PhraseItem>> parse() {
        loia::Vec<PhraseItem> items;
        for (auto token = peek(); !token.empty(); token = peek()) {
            item_index = items.size();
            member_index.reset();
            if (item_index == 0 && is_voice_prefix(token))
                return fail(token, "a voice prefix is not phrase content", {}, PhraseTextError::Kind::VOICE_PREFIX);
            if (source.starts_with(":|")) return repeat_barline();
            if (is_measure_repeat(token)) {
                auto repeat = measure_repeat();
                if (!repeat) return loia::Unexpected(loia::move(repeat.error()));
                items.emplace_back(*repeat);
            } else if (take('|')) {
                items.emplace_back(BarCheck{});
            } else if (take('@')) {
                const auto off_token = next();
                const auto off = phrase_fraction(off_token);
                if (!off) return fail(off_token, "invalid offset", "a nonnegative fraction such as 0 or 1/4");
                items.emplace_back(OffsetSeek{*off});
            } else if (is_tuplet_count(token)) {
                auto group = tuplet();
                if (!group) return loia::Unexpected(loia::move(group.error()));
                items.emplace_back(loia::move(*group));
            } else {
                auto entry = event();
                if (!entry) return loia::Unexpected(loia::move(entry.error()));
                items.emplace_back(loia::move(*entry));
            }
        }
        return items;
    }

private:
    static constexpr StrView whitespace = " \t\r\n";
    static constexpr StrView punctuation = "[]():~|@";
    static constexpr StrView delimiters = " \t\r\n[]():~|@";
    static constexpr int max_tuplet_depth = 8;

    StrView source;
    loia::usize item_index = 0;
    loia::Optional<loia::usize> member_index;

    loia::Unexpected<PhraseTextError> fail(StrView token, StrView reason, StrView expected,
                                           PhraseTextError::Kind kind = PhraseTextError::Kind::SYNTAX) const {
        return loia::Unexpected(PhraseTextError{kind, item_index, member_index, loia::String(token), reason, loia::String(expected)});
    }

    loia::Unexpected<PhraseTextError> repeat_barline() const {
        return fail(":|", "a repeat barline is not phrase content", {}, PhraseTextError::Kind::REPEAT_BARLINE);
    }

    StrView peek() {
        source.remove_prefix(source.find_first_not_of(whitespace).value_or(source.size()));
        if (source.empty()) return {};
        if (punctuation.contains(source.front())) return source.substr(0, 1);
        return source.substr(0, source.find_first_of(delimiters).value_or(source.size()));
    }

    bool followed_by(StrView token, char c) const {
        auto rest = source.substr(token.size());
        rest.remove_prefix(rest.find_first_not_of(whitespace).value_or(rest.size()));
        return !rest.empty() && rest.front() == c;
    }

    bool is_measure_repeat(StrView token) const { return token == "repeat" && followed_by(token, '('); }

    static bool is_voice_prefix(StrView token) {
        if (!token.starts_with('s')) return false;
        loia::usize i = 1;
        while (i < token.size() && token[i] >= '0' && token[i] <= '9') ++i;
        if (i == 1 || i >= token.size() || token[i] != 'v') return false;
        const loia::usize v_start = ++i;
        while (i < token.size() && token[i] >= '0' && token[i] <= '9') ++i;
        return i > v_start && i == token.size();
    }

    StrView next() {
        const auto token = peek();
        source.remove_prefix(token.size());
        return token;
    }

    bool take(char c) {
        const auto token = peek();
        if (token.size() != 1 || token.front() != c) return false;
        source.remove_prefix(1);
        return true;
    }

    bool take_adjacent(char c) {
        if (source.empty() || source.front() != c) return false;
        source.remove_prefix(1);
        return true;
    }

    Parsed<void> expect(char c) {
        if (!take(c)) return fail(peek(), "unexpected input", loia::format("'{}'", c).view());
        return {};
    }

    static bool is_tuplet_count(StrView token) {
        return !token.empty() && (token.front() == '-' || (token.front() >= '0' && token.front() <= '9'));
    }

    Parsed<int> tuplet_count() {
        const auto token = next();
        const auto value = loia::from_chars<int>(token);
        if (!value || *value <= 0 || loia::format("{}", *value) != token)
            return fail(token, "invalid tuplet count", "a positive canonical decimal integer");
        return *value;
    }

    Parsed<EntryPitch> pitch(StrView token) const {
        if (token.starts_with('d')) {
            const auto key = parse_drum_key(token);
            if (!key) return fail(token, key.error().reason, key.error().expected);
            return *key;
        }
        constexpr StrView names = "CDEFGAB";
        if (token.empty() || !names.contains(token.front()))
            return fail(token, "invalid pitch", "a spelled pitch such as Eb4, drum d36, or rest r");
        const auto spelled = parse_spelled_pitch(token);
        if (!spelled) return fail(token, spelled.error().reason, spelled.error().expected);
        return *spelled;
    }

    // Attributes sit against their pitch, so "(elapsed=...)" after an event is never taken for one.
    Parsed<NoteAttrs> attributes() {
        NoteAttrs attrs;
        while (source.starts_with('(')) {
            const auto rest = source.substr(1);
            const auto word = rest.substr(0, rest.find_first_of(delimiters).value_or(rest.size()));
            const bool head = word.starts_with("head=");
            if (word != "ghost" && word != "dead" && !head) break;
            constexpr StrView once = "each of ghost, dead and head at most once";
            if (head) {
                if (attrs.head) return fail(word, "duplicate note attribute", once);
                if (!is_notehead_token(word.substr(5))) return fail(word, "invalid notehead", "head=<notehead name> such as head=cross");
                attrs.head = loia::String(word.substr(5));
            } else {
                bool &flag = word == "ghost" ? attrs.ghost : attrs.dead;
                if (flag) return fail(word, "duplicate note attribute", once);
                flag = true;
            }
            source.remove_prefix(1 + word.size());
            if (!take_adjacent(')')) return fail(peek(), "unclosed note attribute", "')'");
        }
        return attrs;
    }

    Parsed<Fraction> duration(int default_denominator) {
        // Looking for the suffix skips whitespace; an event without one keeps it, so a following "~" stays a
        // separate leading tie instead of becoming this event's adjacent trailing tie.
        const auto before = source;
        if (peek() != ":" || source.starts_with(":|")) {
            source = before;
            return Fraction{1, default_denominator};
        }
        source.remove_prefix(1);
        const auto token = next();
        auto name = token;
        int dots = 0;
        while (name.ends_with('.')) {
            ++dots;
            name.remove_suffix(1);
        }
        if (dots > 2) return fail(token, "invalid duration", "at most two duration dots");
        constexpr StrView names[]{"w", "h", "q", "e", "s", "32", "64"};
        const auto *const last = names + (sizeof(names) / sizeof(names[0]));
        const auto *const it = loia::find(names, last, name);
        const auto value = it == last ? phrase_fraction(name) : Fraction{1, 1LL << (it - names)};
        if (!value || !value->num) {
            return fail(token, "invalid duration",
                        "w, h, q, e, s, 32, 64, or a positive fraction such as 3/8 with canonical decimal terms");
        }
        const auto numerator = value->num * ((2 << dots) - 1);
        const auto denominator = value->den * (1 << dots);
        const auto divisor = loia::gcd(numerator, denominator);
        if (numerator / divisor > max_term || denominator / divisor > max_term)
            return fail(token, "invalid duration", "a duration representable in engine ticks");
        return Fraction{numerator / divisor, denominator / divisor};
    }

    Parsed<PhraseEvent> chord(int default_denominator, bool allow_tie = true) {
        constexpr StrView grace_tie = "no tie on a grace note or chord";
        constexpr StrView rest_tie = "a note or chord; rests cannot be tied";
        PhraseEvent result;
        const bool leading_tie = take('~');
        if (leading_tie && !allow_tie) return fail("~", "invalid tie", grace_tie);
        const bool bracket = take('[');
        do {
            const bool member_incoming = bracket ? take('~') : false;
            if (member_incoming && !allow_tie) return fail("~", "invalid tie", grace_tie);
            const auto token = next();
            if (bracket && token.empty()) return fail(token, "unclosed chord", "a chord member or ']'");
            if (token == "@") return fail(token, "invalid offset jump", "offset jumps (@...) are only allowed between top-level items");
            if (token == "r") {
                if (bracket) return fail(token, "invalid chord member", "a spelled pitch or drum key");
                if (leading_tie || take_adjacent('~')) return fail("~", "invalid tie", rest_tie);
                break;
            }
            auto member = pitch(token);
            if (!member) return loia::Unexpected(loia::move(member.error()));
            if (!result.notes.empty() && result.notes.front().pitch.index() != member->index())
                return fail(token, "mixed chord", "all spelled pitches or all drum keys");
            auto attrs = attributes();
            if (!attrs) return loia::Unexpected(loia::move(attrs.error()));
            const bool tied = take_adjacent('~');
            if (tied && !allow_tie) return fail("~", "invalid tie", grace_tie);
            result.notes.push_back(PhraseNote{*member, tied, leading_tie || member_incoming, loia::move(*attrs)});
        } while (bracket && !take(']'));

        const bool chord_tie = bracket && take_adjacent('~');
        if (chord_tie && !allow_tie) return fail("~", "invalid tie", grace_tie);
        auto written_duration = duration(default_denominator);
        if (!written_duration) return loia::Unexpected(loia::move(written_duration.error()));
        result.written_duration = *written_duration;
        const bool trailing_tie = take_adjacent('~');
        if (trailing_tie) {
            if (!allow_tie) return fail("~", "invalid tie", grace_tie);
            if (result.notes.empty()) return fail("~", "invalid tie", rest_tie);
        }
        if (trailing_tie || chord_tie) {
            for (auto &note : result.notes) note.tie_to_next = true;
        }
        return result;
    }

    Parsed<loia::Vec<PhraseGrace>> graces(bool after) {
        loia::Vec<PhraseGrace> result;
        for (;;) {
            const auto kind = parse_grace_kind(peek());
            if (!kind || after != is_after_grace(*kind)) return result;
            next();
            if (auto open = expect('('); !open) return loia::Unexpected(loia::move(open.error()));
            const auto notes_token = peek();
            auto entry = chord(grace_denominator(*kind), false);
            if (!entry) return loia::Unexpected(loia::move(entry.error()));
            if (entry->notes.empty()) return fail(notes_token, "invalid grace", "a note or chord");
            if (auto close = expect(')'); !close) return loia::Unexpected(loia::move(close.error()));
            result.push_back(PhraseGrace{*kind, entry->written_duration, loia::move(entry->notes)});
        }
    }

    // "repeat(N)" with an optional duration, which a measure repeat does not keep.
    Parsed<MeasureRepeat> measure_repeat() {
        const auto malformed = [this] {
            return fail("repeat(", "invalid measure repeat", "repeat(N) with a positive canonical decimal count",
                        PhraseTextError::Kind::MEASURE_REPEAT);
        };
        next();
        next();
        const auto token = next();
        const auto count = loia::from_chars<loia::i32>(token);
        if (!count || *count <= 0 || loia::format("{}", *count) != token || !take(')')) return malformed();
        if (auto length = duration(1); !length) return loia::Unexpected(loia::move(length.error()));
        return MeasureRepeat{*count};
    }

    Parsed<PhraseEvent> event() {
        const auto head = peek();
        if (source.starts_with(":|")) return repeat_barline();
        if (is_measure_repeat(head))
            return fail("repeat(", "a measure repeat cannot stand inside a tuplet", {}, PhraseTextError::Kind::MEASURE_REPEAT);
        auto before = graces(false);
        if (!before) return loia::Unexpected(loia::move(before.error()));
        auto result = chord(4);
        if (!result) return result;
        result->before = loia::move(*before);
        auto after = graces(true);
        if (!after) return loia::Unexpected(loia::move(after.error()));
        result->after = loia::move(*after);
        if (take('(')) {
            const auto spec = next();
            const auto value = spec.starts_with("elapsed=") ? phrase_fraction(spec.substr(8)) : loia::nullopt;
            if (!value || !value->num)
                return fail(spec, "invalid elapsed annotation", "elapsed=<positive fraction> such as (elapsed=1/24)");
            if (auto close = expect(')'); !close) return loia::Unexpected(loia::move(close.error()));
            result->expected_elapsed = *value;
        }
        return result;
    }

    Parsed<TupletGroup> tuplet(int depth = 1) {
        constexpr StrView member = "a note, chord, or rest (or nested tuplet)";
        if (depth > max_tuplet_depth) return fail(peek(), "tuplet nesting too deep", "at most 8 nested tuplet levels");
        auto actual = tuplet_count();
        if (!actual) return loia::Unexpected(loia::move(actual.error()));
        if (auto separator = expect(':'); !separator) return loia::Unexpected(loia::move(separator.error()));
        auto normal = tuplet_count();
        if (!normal) return loia::Unexpected(loia::move(normal.error()));
        if (auto open = expect('('); !open) return loia::Unexpected(loia::move(open.error()));
        TupletGroup result{*actual, *normal, {}};
        if (const auto token = peek(); token == ")") return fail(token, "empty tuplet", member);
        const auto prev_member = member_index;
        while (!take(')')) {
            member_index = result.members.size();
            const auto token = peek();
            if (token.empty()) return fail(token, "unclosed tuplet", "')'");
            if (token == "|") return fail(token, "invalid tuplet member", member);
            if (token == "@") return fail(token, "invalid offset jump", "offset jumps (@...) are only allowed outside tuplets");
            if (is_tuplet_count(token)) {
                auto inner = tuplet(depth + 1);
                if (!inner) return loia::Unexpected(loia::move(inner.error()));
                result.members.emplace_back(loia::make_arc<const TupletGroup>(loia::move(*inner)));
            } else {
                auto entry = event();
                if (!entry) return loia::Unexpected(loia::move(entry.error()));
                result.members.emplace_back(loia::move(*entry));
            }
        }
        member_index = prev_member;
        return result;
    }
};

// ---------------------------------------------------------------------------
// Printer
// ---------------------------------------------------------------------------

void print_chord(loia::String &out, const loia::Vec<PhraseNote> &notes) {
    if (notes.empty()) {
        out += "r";
        return;
    }
    if (notes.size() > 1) out += "[";
    for (loia::usize i = 0; i < notes.size(); ++i) {
        const auto &note = notes[i];
        if (i) out += " ";
        if (note.tie_from_prev) out += "~";
        if (const auto *spelled = loia::get_if<SpelledPitch>(&note.pitch))
            out += format_spelled_pitch(*spelled);
        else
            loia::format_to(out, "d{}", loia::get<DrumKey>(note.pitch).key);
        if (note.attrs.ghost) out += "(ghost)";
        if (note.attrs.dead) out += "(dead)";
        if (note.attrs.head) loia::format_to(out, "(head={})", *note.attrs.head);
        if (note.tie_to_next) out += "~";
    }
    if (notes.size() > 1) out += "]";
}

void print_grace(loia::String &out, const PhraseGrace &grace) {
    out += grace_kind_token(grace.kind);
    out += "(";
    print_chord(out, grace.notes);
    loia::format_to(out, ":{})", format_fraction(grace.written_duration));
}

void print_event(loia::String &out, const PhraseEvent &event) {
    for (const auto &grace : event.before) {
        print_grace(out, grace);
        out += " ";
    }
    print_chord(out, event.notes);
    loia::format_to(out, ":{}", format_fraction(event.written_duration));
    for (const auto &grace : event.after) {
        out += " ";
        print_grace(out, grace);
    }
    if (event.expected_elapsed) loia::format_to(out, "(elapsed={})", format_fraction(*event.expected_elapsed));
}

void print_tuplet(loia::String &out, const TupletGroup &group) {
    loia::format_to(out, "{}:{}(", group.actual, group.normal);
    for (loia::usize i = 0; i < group.members.size(); ++i) {
        if (i) out += " ";
        if (const auto *event = loia::get_if<PhraseEvent>(&group.members[i]))
            print_event(out, *event);
        else
            print_tuplet(out, *loia::get<loia::Arc<const TupletGroup>>(group.members[i]));
    }
    out += ")";
}

// ---------------------------------------------------------------------------
// Window to phrase
// ---------------------------------------------------------------------------

Fraction add(Fraction a, Fraction b) {
    const auto common = loia::gcd(a.den, b.den);
    return {a.num * (b.den / common) + b.num * (a.den / common), a.den * (b.den / common)};
}

Fraction multiply(Fraction a, Fraction b) {
    const auto g1 = loia::gcd(a.num, b.den);
    const auto g2 = loia::gcd(b.num, a.den);
    return {(a.num / g1) * (b.num / g2), (a.den / g2) * (b.den / g1)};
}

loia::Vec<PhraseNote> phrase_notes(const loia::Vec<NoteMusic> &notes, bool ties) {
    loia::Vec<PhraseNote> out;
    out.reserve(notes.size());
    for (const auto &note : notes) {
        PhraseNote entry{.attrs = note.attrs};
        if (const auto *pitched = loia::get_if<PitchedNote>(&note.pitch))
            entry.pitch = pitched->written;
        else
            entry.pitch = DrumKey{loia::get<DrumNote>(note.pitch).key};
        entry.tie_to_next = ties && note.outgoing.has_value();
        entry.tie_from_prev = ties && note.incoming.has_value();
        out.push_back(loia::move(entry));
    }
    return out;
}

loia::Vec<PhraseGrace> phrase_graces(const loia::Vec<GraceMusic> &graces) {
    loia::Vec<PhraseGrace> out;
    out.reserve(graces.size());
    for (const auto &grace : graces) out.push_back({grace.kind, grace.written_duration, phrase_notes(grace.notes, false)});
    return out;
}

// Rebuilds one voice's nested tuplets from the path each event carries.
struct LaneWriter {
    const MusicWindow &window;
    loia::Vec<PhraseItem> items;

    struct Open {
        ElementId id;
        TupletGroup group;
    };

    loia::Vec<Open> open;

    const TupletMusic *tuplet(ElementId id) const {
        for (const auto &row : window.tuplets)
            if (row.id == id) return &row;
        return nullptr;
    }

    void close_to(loia::usize depth) {
        while (open.size() > depth) {
            auto group = loia::move(open.back().group);
            open.pop_back();
            if (open.empty())
                items.emplace_back(loia::move(group));
            else
                open.back().group.members.emplace_back(loia::make_arc<const TupletGroup>(loia::move(group)));
        }
    }

    void add(const MusicEvent &source) {
        loia::usize shared = 0;
        while (shared < open.size() && shared < source.tuplet_path.size() && open[shared].id == source.tuplet_path[shared]) ++shared;
        close_to(shared);
        Fraction expected = source.written_duration;
        for (loia::usize depth = 0; depth < source.tuplet_path.size(); ++depth) {
            const auto *row = tuplet(source.tuplet_path[depth]);
            const int actual = row ? row->actual : 1, normal = row ? row->normal : 1;
            if (depth >= shared) open.push_back({source.tuplet_path[depth], TupletGroup{actual, normal, {}}});
            if (actual > 0) expected = multiply(expected, {normal, actual});
        }
        PhraseEvent event{.written_duration = source.written_duration};
        if (const auto *chord = loia::get_if<ChordMusic>(&source.body)) {
            event.notes = phrase_notes(chord->notes, true);
            event.before = phrase_graces(chord->before);
            event.after = phrase_graces(chord->after);
        }
        if (expected != source.elapsed_duration) event.expected_elapsed = source.elapsed_duration;
        if (open.empty())
            items.emplace_back(loia::move(event));
        else
            open.back().group.members.emplace_back(loia::move(event));
    }
};

} // namespace

bool TupletGroup::operator==(const TupletGroup &other) const noexcept {
    if (actual != other.actual || normal != other.normal || members.size() != other.members.size()) return false;
    for (loia::usize i = 0; i < members.size(); ++i) {
        const auto *event = loia::get_if<PhraseEvent>(&members[i]);
        const auto *other_event = loia::get_if<PhraseEvent>(&other.members[i]);
        if (bool(event) != bool(other_event)) return false;
        if (event ? !(*event == *other_event) :
                    !(*loia::get<loia::Arc<const TupletGroup>>(members[i]) == *loia::get<loia::Arc<const TupletGroup>>(other.members[i])))
            return false;
    }
    return true;
}

loia::Expected<loia::Vec<PhraseItem>, PhraseTextError> parse_phrase(loia::StrView text) { return Parser(text).parse(); }

loia::String print_phrase(loia::Span<const PhraseItem> items) {
    loia::String out;
    for (const auto &item : items) {
        if (!out.empty()) out += " ";
        loia::visit(
            [&](const auto &entry) {
                using T = loia::remove_cvref_t<decltype(entry)>;
                if constexpr (loia::SameAs<T, PhraseEvent>) {
                    print_event(out, entry);
                } else if constexpr (loia::SameAs<T, TupletGroup>) {
                    print_tuplet(out, entry);
                } else if constexpr (loia::SameAs<T, BarCheck>) {
                    out += "|";
                } else if constexpr (loia::SameAs<T, OffsetSeek>) {
                    loia::format_to(out, "@{}", format_fraction(entry.offset));
                } else {
                    loia::format_to(out, "repeat({})", entry.count);
                }
            },
            item);
    }
    return out;
}

loia::Vec<PhraseLane> to_phrase(const MusicWindow &window) {
    struct Track {
        loia::i32 staff, voice;

        bool operator==(const Track &) const = default;
    };

    loia::Vec<Track> tracks;
    for (const auto &bar : window.measures) {
        for (const auto &voice : bar.voices) {
            const Track track{voice.staff, voice.voice};
            if (!voice.events.empty() && loia::find(tracks.begin(), tracks.end(), track) == tracks.end()) tracks.push_back(track);
        }
    }
    loia::sort(tracks.begin(), tracks.end(),
               [](const Track &a, const Track &b) noexcept { return a.staff != b.staff ? a.staff < b.staff : a.voice < b.voice; });

    loia::Vec<PhraseLane> lanes;
    for (const auto track : tracks) {
        // A lane runs while its voice fills each bar to the barline; a bar the voice leaves short or skips ends it.
        loia::Optional<LaneWriter> writer;
        Position start;
        const auto finish = [&] {
            if (!writer) return;
            writer->close_to(0);
            lanes.push_back({start, PitchDomain::Written, loia::move(writer->items)});
            writer.reset();
        };
        for (const auto &bar : window.measures) {
            const auto found = loia::find_if(bar.voices.begin(), bar.voices.end(), [&](const VoiceEvents &voice) noexcept {
                return voice.staff == track.staff && voice.voice == track.voice;
            });
            if (found == bar.voices.end() || found->events.empty()) {
                finish();
                continue;
            }
            Fraction cursor;
            for (const auto &event : found->events) {
                if (!writer) {
                    writer.emplace(LaneWriter{window, {}, {}});
                    start = {bar.measure.id, event.offset, track.staff, track.voice, bar.measure.index};
                } else if (event.offset != cursor && writer->open.empty()) {
                    writer->items.emplace_back(OffsetSeek{event.offset});
                }
                const auto *rest = loia::get_if<RestMusic>(&event.body);
                if (rest && rest->measure_repeat_count) {
                    writer->close_to(0);
                    writer->items.emplace_back(MeasureRepeat{*rest->measure_repeat_count});
                } else {
                    writer->add(event);
                }
                cursor = add(event.offset, event.elapsed_duration);
            }
            writer->close_to(0);
            if (cursor != bar.measure.duration) {
                finish();
                continue;
            }
            writer->items.emplace_back(BarCheck{});
        }
        finish();
    }
    return lanes;
}

} // namespace engrave
