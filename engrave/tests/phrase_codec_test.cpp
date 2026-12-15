// SPDX-License-Identifier: GPL-3.0-only

#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave;
import engrave.api.internal;
import engrave.score.dom;
import engrave.score.types;
import engrave.test_core;
import engrave.test_music_api;

using namespace engrave;
using namespace music_api_test;

namespace {

// SplitMix64: a fixed seed keeps every generated phrase reproducible.
struct Random {
    loia::u64 state;

    loia::u64 next() {
        loia::u64 z = (state += 0x9e3779b97f4a7c15ULL);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        return z ^ (z >> 31);
    }

    int below(int bound) { return static_cast<int>(next() % static_cast<loia::u64>(bound)); }

    bool one_in(int n) { return below(n) == 0; }
};

struct Generator {
    Random random;

    Fraction duration() {
        if (random.one_in(4)) return {1 + random.below(15), 1 + random.below(24)};
        return {1 + 2 * random.below(4), loia::i64{1} << random.below(8)};
    }

    NoteAttrs attrs() {
        static constexpr loia::StrView heads[] = {"cross", "diamond", "triangle-up", "slashed1", "do-walker", "normal"};
        NoteAttrs out{random.one_in(5), random.one_in(7)};
        if (random.one_in(5)) out.head = loia::String(heads[random.below(6)]);
        return out;
    }

    loia::Vec<PhraseNote> notes(int count, bool ties) {
        const bool drums = random.one_in(4);
        loia::Vec<PhraseNote> out;
        for (int i = 0; i < count; ++i) {
            PhraseNote note{.attrs = attrs()};
            if (drums)
                note.pitch = DrumKey{random.below(128)};
            else
                note.pitch = SpelledPitch{static_cast<StepName>(random.below(7)), random.below(7) - 3, random.below(13) - 2};
            note.tie_to_next = ties && random.one_in(4);
            note.tie_from_prev = ties && random.one_in(4);
            out.push_back(loia::move(note));
        }
        return out;
    }

    loia::Vec<PhraseGrace> graces(bool after) {
        static constexpr GraceKind before_kinds[] = {GraceKind::Acciaccatura, GraceKind::Appoggiatura, GraceKind::Grace4,
                                                     GraceKind::Grace16, GraceKind::Grace32};
        static constexpr GraceKind after_kinds[] = {GraceKind::Grace8After, GraceKind::Grace16After, GraceKind::Grace32After};
        loia::Vec<PhraseGrace> out;
        for (int i = random.below(6) - 3; i > 0; --i) {
            const auto kind = after ? after_kinds[random.below(3)] : before_kinds[random.below(5)];
            out.push_back({kind, duration(), notes(1 + random.below(3), false)});
        }
        return out;
    }

    PhraseEvent event() {
        PhraseEvent out{.written_duration = duration(), .notes = notes(random.below(5), true)};
        out.before = graces(false);
        out.after = graces(true);
        if (random.one_in(6)) out.expected_elapsed = duration();
        return out;
    }

    TupletGroup tuplet(int depth) {
        TupletGroup out{1 + random.below(13), 1 + random.below(9), {}};
        for (int i = 1 + random.below(4); i > 0; --i) {
            if (depth < 8 && random.one_in(5))
                out.members.emplace_back(loia::make_arc<const TupletGroup>(tuplet(depth + 1)));
            else
                out.members.emplace_back(event());
        }
        return out;
    }

    loia::Vec<PhraseItem> items() {
        loia::Vec<PhraseItem> out;
        for (int i = random.below(9); i > 0; --i) {
            switch (random.below(20)) {
                case 0:
                case 1: out.emplace_back(BarCheck{}); break;
                case 2:
                case 3: out.emplace_back(OffsetSeek{{random.below(32), loia::i64{1} << random.below(6)}}); break;
                case 4: out.emplace_back(MeasureRepeat{1 + random.below(4)}); break;
                case 5:
                case 6:
                case 7: out.emplace_back(tuplet(1)); break;
                default: out.emplace_back(event()); break;
            }
        }
        return out;
    }
};

loia::Vec<PhraseItem> parsed(loia::StrView text) {
    auto items = parse_phrase(text);
    if (!items)
        loia::panic(loia::format("{}: {} at item {}, token '{}'", text, items.error().reason, items.error().item, items.error().token));
    return loia::move(*items);
}

const PhraseEvent &event(const PhraseItem &item) { return loia::get<PhraseEvent>(item); }

// Every bar of the selected score, read in windows the capture budget accepts.
template <class Visit>
void each_window(Document &document, Visit visit) {
    const auto bars = document.measure_ids();
    REQUIRE(bars, "{}", bars.error().message);
    const auto total = static_cast<loia::i32>(bars->size());
    loia::i32 count = 64;
    for (loia::i32 first = 0; first < total;) {
        const auto window = document.read_music({.first_measure = first, .measure_count = loia::min(count, total - first)});
        if (!window && window.error().code == ErrorCode::RESOURCE_LIMIT && count > 1) {
            count /= 2;
            continue;
        }
        REQUIRE(window, "{}", window.error().message);
        visit(*window);
        first += static_cast<loia::i32>(window->measures.size());
    }
}

// Marks as another document can take them: no ids, and bars named by the target's own.
void rebase(MarkAnchor &anchor, loia::Span<const ElementId> bars) {
    anchor.event.reset();
    if (anchor.grace) anchor.grace->chord.reset();
    anchor.at.measure = bars[static_cast<loia::usize>(anchor.at.measure_index)];
}

Mark rebased(Mark mark, loia::Span<const ElementId> bars) {
    mark.id.reset();
    rebase(mark.start, bars);
    if (mark.end) rebase(*mark.end, bars);
    return mark;
}

loia::Vec<Mark> marks_of(const MusicWindow &window, loia::Span<const ElementId> bars) {
    loia::Vec<Mark> out;
    for (const auto &bar : window.measures)
        for (const auto &mark : bar.markings) out.push_back(rebased(mark, bars));
    for (const auto &line : window.spanners) out.push_back(rebased(line, bars));
    return out;
}

Phrase phrase_of(const MusicWindow &window, loia::Span<const ElementId> bars) {
    Phrase phrase{.lanes = to_phrase(window), .markings = marks_of(window, bars)};
    for (auto &lane : phrase.lanes) lane.start.measure = bars[static_cast<loia::usize>(lane.start.measure_index)];
    return phrase;
}

loia::Box<Document> empty_bars(int count) {
    loia::String measures = R"(<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Rest><durationType>measure</durationType><duration>1/1</duration></Rest></voice></Measure>)";
    for (int i = 1; i < count; ++i)
        measures += "<Measure><voice><Rest><durationType>measure</durationType><duration>1/1</duration></Rest></voice></Measure>";
    auto document = open_fixture(piano_score_xml(measures));
    if (!document) loia::panic(document.error().message);
    return loia::move(*document);
}

MusicWindow read_all(Document &document, int bars) {
    auto window = document.read_music({.measure_count = bars});
    if (!window) loia::panic(window.error().message);
    return loia::move(*window);
}

void write(Document &document, const Phrase &phrase) {
    const auto written = document.write_phrase(phrase);
    REQUIRE(written, "{}", written.error().message);
    REQUIRE(!written->rejection, "{}", written->rejection->error.message);
}

} // namespace

TEST("PhraseCodec/GeneratedPhrasesPrintAndParseBack") {
    Generator generator{{0x5eed'c0de'2026'1215ULL}};
    for (int i = 0; i < 8000; ++i) {
        const auto items = generator.items();
        const auto text = print_phrase(items);
        const auto back = parse_phrase(text);
        REQUIRE(back, "case {}: {}: {} at item {}, token '{}'", i, text, back.error().reason, back.error().item, back.error().token);
        REQUIRE(*back == items, "case {}: {} reprinted as {}", i, text, print_phrase(*back));
    }
}

TEST("PhraseCodec/GoldenCorpusLanesPrintAndParseBack") {
    loia::usize lanes = 0, opened = 0;
    const auto &corpus = engrave::test::core_env().inputs_corpus;
    REQUIRE(corpus.size() >= engrave::test::core_env().golden_corpus.size());
    for (const auto &path : corpus) {
        auto document = engrave::test::core_env().engine->open(path);
        if (!document) continue;
        ++opened;
        each_window(**document, [&](const MusicWindow &window) {
            for (const auto &lane : to_phrase(window)) {
                const auto text = print_phrase(lane.items);
                const auto back = parse_phrase(text);
                REQUIRE(back, "{}: {}: {} at item {}, token '{}'", path, text, back.error().reason, back.error().item, back.error().token);
                CHECK(*back == lane.items, "{}: {}", path, text);
                ++lanes;
            }
        });
    }
    CHECK(lanes > opened);
    CHECK(opened * 4 >= corpus.size() * 3, "{} of {} fixtures opened", opened, corpus.size());
}

TEST("PhraseCodec/SyntaxEdgesAndDiagnostics") {
    // Durations, grace defaults and ties as the grammar documents them.
    const auto items = parsed("acciac([D5 F#5]:e) [Eb4~ B#3]:q | 3:2([d36 d42]:e r:e Cb4:e) @1/2 ~C4 :h. after8(B4) (elapsed=7/8)");
    REQUIRE(items.size() == 5u);
    const auto &chord = event(items[0]);
    REQUIRE((chord.notes.size() == 2u && chord.before.size() == 1u));
    CHECK((chord.notes[0].tie_to_next && !chord.notes[1].tie_to_next));
    CHECK(chord.before[0].written_duration == (Fraction{1, 8}));
    CHECK(chord.before[0].notes.size() == 2u);
    CHECK(loia::holds_alternative<BarCheck>(items[1]));
    const auto &tuplet = loia::get<TupletGroup>(items[2]);
    CHECK((tuplet.actual == 3 && tuplet.normal == 2 && tuplet.members.size() == 3u));
    CHECK(loia::get<OffsetSeek>(items[3]).offset == (Fraction{1, 2}));
    const auto &tied = event(items[4]);
    CHECK((tied.notes[0].tie_from_prev && !tied.notes[0].tie_to_next));
    CHECK(tied.written_duration == (Fraction{3, 4}));
    CHECK((tied.after.size() == 1u && tied.expected_elapsed == Fraction{7, 8}));

    // Whitespace before "~" starts the next event's incoming tie; adjacency keeps it an outgoing one.
    const auto ties = parsed("[C4 E4] ~C4 D4~ [E4 G4]~ r ~F4:e");
    REQUIRE(ties.size() == 6u);
    CHECK((!event(ties[0]).notes[0].tie_to_next && event(ties[1]).notes[0].tie_from_prev));
    CHECK((event(ties[2]).notes[0].tie_to_next && event(ties[3]).notes[1].tie_to_next));
    CHECK((event(ties[4]).notes.empty() && event(ties[5]).notes[0].tie_from_prev));

    // Attributes sit against their pitch, on principal and grace notes alike, and never read as an elapsed check.
    const auto attributed =
        parsed("acciac(d38(ghost):s) [C4(ghost)(head=cross)~ E4(dead)]:q G4(head=diamond)(dead)~(elapsed=1/4) C4 (elapsed=1/4)");
    REQUIRE(attributed.size() == 3u);
    const auto &first = event(attributed[0]);
    CHECK(first.before[0].notes[0].attrs == (NoteAttrs{.ghost = true}));
    CHECK(first.notes[0].attrs == (NoteAttrs{true, false, loia::String("cross")}));
    CHECK((first.notes[0].tie_to_next && first.notes[1].attrs == NoteAttrs{.dead = true}));
    CHECK(event(attributed[1]).notes[0].attrs == (NoteAttrs{false, true, loia::String("diamond")}));
    CHECK((event(attributed[1]).notes[0].tie_to_next && event(attributed[1]).expected_elapsed.has_value()));
    CHECK((event(attributed[2]).notes[0].attrs == NoteAttrs{} && event(attributed[2]).expected_elapsed.has_value()));
    CHECK(print_phrase(attributed) ==
          "acciac(d38(ghost):1/16) [C4(ghost)(head=cross)~ E4(dead)]:1/4 G4(dead)(head=diamond)~:1/4(elapsed=1/4) C4:1/4(elapsed=1/4)");

    // A measure repeat is a top-level item; its duration is checked and dropped.
    const auto repeats = parsed("repeat(2):1/1 | repeat(1)");
    REQUIRE(repeats.size() == 3u);
    CHECK((loia::get<MeasureRepeat>(repeats[0]).count == 2 && loia::get<MeasureRepeat>(repeats[2]).count == 1));
    CHECK(print_phrase(repeats) == "repeat(2) | repeat(1)");

    struct Refusal {
        loia::StrView text;
        loia::usize item;
        loia::Optional<loia::usize> member;
        loia::StrView token;
        loia::StrView expected;
        PhraseTextError::Kind kind = PhraseTextError::Kind::SYNTAX;
    };

    using Kind = PhraseTextError::Kind;
    const Refusal refusals[] = {
        {"C4 q4", 1, {}, "q4", "a spelled pitch such as Eb4, drum d36, or rest r"},
        {"C4:q D4:q [C4 q]", 2, {}, "q", "a spelled pitch such as Eb4, drum d36, or rest r"},
        {"C0004", 0, {}, "C0004", "canonical decimal integer"},
        {"d128", 0, {}, "d128", "d0 to d127"},
        {"[C4 d36]", 0, {}, "d36", "all spelled pitches or all drum keys"},
        {"D4:q...", 0, {}, "q...", "at most two duration dots"},
        {"D4:01/8", 0, {}, "01/8", "canonical decimal terms"},
        {"3:02(A4:e G4:e F4:e)", 0, {}, "02", "positive canonical decimal integer"},
        {"3:2(A4:e |", 0, 1u, "|", "a note, chord, or rest"},
        {"acciac D5", 0, {}, "D5", "'('"},
        {"C4 after8(D5", 0, {}, "", "')'"},
        {"r~", 0, {}, "~", "rests cannot be tied"},
        {"~r:q", 0, {}, "~", "rests cannot be tied"},
        {"acciac(D5~) C4", 0, {}, "~", "no tie on a grace note or chord"},
        {"acciac([~D5 E5]) C4", 0, {}, "~", "no tie on a grace note or chord"},
        {"3:2(A4:e @1/4 G4:e)", 0, 1u, "@", "only allowed outside tuplets"},
        {"[C4 @1/4 E4]", 0, {}, "@", "only allowed between top-level items"},
        {"@-1/4 C4", 0, {}, "-1/4", "a nonnegative fraction"},
        {"C4(elapsed=0)", 0, {}, "elapsed=0", "elapsed=<positive fraction>"},
        {"C4(foo=1/4)", 0, {}, "foo=1/4", "elapsed=<positive fraction>"},
        {"C4(ghost)(ghost)", 0, {}, "ghost", "at most once"},
        {"C4(head=moon)", 0, {}, "head=moon", "head=<notehead name>"},
        {"C4(dead", 0, {}, "", "')'"},
        {"r(ghost)", 0, {}, "ghost", "elapsed=<positive fraction>"},
        {"3:2(3:2(3:2(3:2(3:2(3:2(3:2(3:2(3:2(C4:64)))))))))", 0, 0u, "3", "at most 8 nested tuplet levels"},
        {"s1v1 C4:1/4", 0, {}, "s1v1", "", Kind::VOICE_PREFIX},
        {"C4:1/4 :|", 1, {}, ":|", "", Kind::REPEAT_BARLINE},
        {"3:2(repeat(2):1/8)", 0, 0u, "repeat(", "", Kind::MEASURE_REPEAT},
        {"repeat(0)", 0, {}, "repeat(", "positive canonical decimal count", Kind::MEASURE_REPEAT},
    };
    for (const auto &refusal : refusals) {
        const auto refused = parse_phrase(refusal.text);
        REQUIRE(!refused, "{}", refusal.text);
        const auto &error = refused.error();
        CHECK(error.kind == refusal.kind, "{}", refusal.text);
        CHECK((error.item == refusal.item && error.member == refusal.member), "{}: item {}", refusal.text, error.item);
        CHECK(error.token == refusal.token, "{}: token '{}'", refusal.text, error.token);
        CHECK(error.expected.contains(refusal.expected), "{}: expected '{}'", refusal.text, error.expected);
        CHECK(!error.reason.empty(), "{}", refusal.text);
    }
}

TEST("PhraseCodec/WindowTextStopsOnABarUnderItsBudget") {
    auto document = empty_bars(4);
    const auto bars = *document->measure_ids();
    write(*document,
          {.lanes = loia::Vec<PhraseLane>::of(PhraseLane{{bars[0]}, PitchDomain::Concert, parsed("C4 D4 E4 F4 | G4:h A4:h | B4:w")}),
           .markings =
               loia::Vec<Mark>::of(Mark{.start = {.at = {bars[1]}}, .end = MarkAnchor{.at = {bars[1], {1, 2}}}, .body = SlurMark{}})});
    const auto window = read_all(*document, 4);
    const auto whole = print_window(window);
    CHECK(!whole.next_measure);
    CHECK(whole.text.contains("\nBar 4 len=1/1"));
    CHECK(whole.text.contains("\nSpanners: Slur 2@0(s1v1)-2@1/2(s1v1)"));

    // The bar that would cross the budget is left out with the lines that start in it.
    const auto second = whole.text.find("Bar 2").value_or(0);
    const auto cut = print_window(window, {.max_bytes = second + 8});
    REQUIRE(cut.next_measure.has_value());
    CHECK(*cut.next_measure == 1);
    CHECK(cut.text == whole.text.view().substr(0, second - 1));
    // The first bar is printed even when it alone exceeds the budget.
    const auto tight = print_window(window, {.max_bytes = 1});
    CHECK((tight.next_measure == 1 && tight.text == cut.text));
    const auto rest = document->read_music({.first_measure = *cut.next_measure, .measure_count = 3});
    REQUIRE(rest);
    CHECK(print_window(*rest).text.contains("Spanners: Slur"));

    // Each voice line of a window is phrase text.
    for (const auto &lane : to_phrase(window)) CHECK(parsed(print_phrase(lane.items)) == lane.items);
    CHECK(whole.text.contains("s1v1 " + print_phrase(parsed("C4 D4 E4 F4"))));
}

TEST("PhraseCodec/SecondaryVoiceGapAfterTriplet") {
    auto source = open_fixture(piano_score_xml(R"(<Measure>
<voice><Rest><durationType>measure</durationType></Rest></voice><voice>
<Tuplet><normalNotes>2</normalNotes><actualNotes>3</actualNotes><baseNote>eighth</baseNote></Tuplet>
<Chord><durationType>eighth</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord><endTuplet/>
<location><fractions>1/4</fractions></location>
<Chord><durationType>quarter</durationType><Note><pitch>67</pitch><tpc>15</tpc></Note></Chord></voice></Measure>)"));
    REQUIRE(source);
    const auto lanes = to_phrase(read_all(**source, 1));
    const auto lane = find_if_in(lanes, [](const auto &item) { return item.start.voice == 1; });
    REQUIRE(lane != lanes.end());
    const auto text = print_phrase(lane->items);
    CHECK(text.contains(") @1/2 "), "{}", text);
    auto clone = empty_bars(1);
    PhraseLane copy{{clone->measure_ids()->front(), {}, 0, 1}, PitchDomain::Written, parsed(text)};
    write(*clone, {.lanes = loia::Vec<PhraseLane>::of(loia::move(copy))});
    const auto window = read_all(*clone, 1);
    const auto &voices = window.measures.front().voices;
    const auto voice = find_if_in(voices, [](const auto &item) { return item.voice == 1; });
    REQUIRE(voice != voices.end());
    const auto quarter =
        find_if_in(voice->events, [](const auto &e) { return loia::get_if<ChordMusic>(&e.body) && e.elapsed_duration == Fraction{1, 4}; });
    REQUIRE(quarter != voice->events.end());
    expect_fraction(quarter->offset, 1, 2);
}

TEST("PhraseCodec/WritingAWindowIntoAnEmptyCloneReadsBackEqual") {
    auto source = empty_bars(4);
    const auto bars = *source->measure_ids();
    const auto lane = [&](int bar, Fraction offset, int voice, loia::StrView text) {
        return PhraseLane{{bars[static_cast<loia::usize>(bar)], offset, 0, voice}, PitchDomain::Concert, parsed(text)};
    };
    write(*source,
          {.lanes = loia::Vec<PhraseLane>::of(
               lane(0, {}, 0,
                    "acciac(D5(ghost):1/8) [C4 E4(head=cross)]~:1/4 [C4 E4]:1/4 3:2(A4:1/8 r:1/8 G4(dead):1/8) F4:1/4 after8(E5:1/8) | "
                    "C4:1/2 5:4(C4:1/16 D4:1/16 E4:1/16 F4:1/16 G4:1/16) G4~:1/4 | ~G4:1/2 3:2(A4:1/4 3:2(B4:1/8 C5:1/8 D5:1/8) E5:1/4) |"),
               lane(1, {1, 4}, 1, "E3:1/4 r:1/2 | C3:1/1"))});
    const auto original = read_all(*source, 4);
    const auto lanes = to_phrase(original);
    REQUIRE(lanes.size() == 2u);
    CHECK(lanes[0].start.measure_index == 0);

    auto clone = empty_bars(4);
    const auto clone_bars = *clone->measure_ids();
    write(*clone, phrase_of(original, clone_bars));
    const auto copy = read_all(*clone, 4);
    CHECK(print_window(copy).text == print_window(original).text);
    const auto copied = to_phrase(copy);
    REQUIRE(copied.size() == lanes.size());
    for (loia::usize i = 0; i < lanes.size(); ++i) {
        CHECK(copied[i].items == lanes[i].items, "{}", print_phrase(copied[i].items));
        CHECK((copied[i].start.offset == lanes[i].start.offset && copied[i].start.voice == lanes[i].start.voice));
        CHECK(copied[i].start.measure_index == lanes[i].start.measure_index);
    }

    // The attributes are written in the entry itself and reach every piece of a note split at the barline.
    auto split = empty_bars(2);
    const auto split_bars = *split->measure_ids();
    const auto entered = split->edit(
        make_batch(EnterNotes{.at = RelativePosition{{0}, 0, 0, {1, 2}},
                              .duration = {1, 1},
                              .pitches = loia::Vec<Pitch>::of(Pitch{60}, Pitch{64}),
                              .attrs = loia::Vec<NoteAttrs>::of(NoteAttrs{.ghost = true}, NoteAttrs{.head = loia::String("cross")})}));
    REQUIRE(!refused(entered));
    CHECK(print_window(read_all(*split, 2))
              .text.contains("[C4(ghost)~ E4(head=cross)~]:1/2\nBar 2 len=1/1\n  s1v1 [~C4(ghost) ~E4(head=cross)]:1/2"));
    expect_refusal(*split,
                   make_batch(EnterNotes{.at = RelativePosition{},
                                         .duration = {1, 4},
                                         .pitches = loia::Vec<Pitch>::of(Pitch{60}),
                                         .attrs = loia::Vec<NoteAttrs>::of(NoteAttrs{}, NoteAttrs{})}),
                   ErrorCode::INVALID_ARGUMENT, "one entry per pitch");
    expect_refusal(*split,
                   make_batch(EnterNotes{.at = RelativePosition{},
                                         .duration = {1, 4},
                                         .pitches = loia::Vec<Pitch>::of(Pitch{60}),
                                         .attrs = loia::Vec<NoteAttrs>::of(NoteAttrs{.head = loia::String("moon")})}),
                   ErrorCode::INVALID_ARGUMENT, "notehead");

    // A measure repeat is read and printed, and refused when written.
    const auto repeat =
        split->write_phrase({.lanes = loia::Vec<PhraseLane>::of(PhraseLane{{split_bars[1]}, PitchDomain::Concert, parsed("repeat(1)")})});
    REQUIRE(!repeat);
    CHECK(repeat.error().code == ErrorCode::UNSUPPORTED);
    CHECK(repeat.error().message.starts_with("lane 0, item 0: "), "{}", repeat.error().message);
}

TEST("PhraseCodec/EveryWritableMarkReadsBackAndCopiesIntoAClone") {
    auto source = empty_bars(4);
    const auto bars = *source->measure_ids();
    write(*source,
          {.lanes = loia::Vec<PhraseLane>::of(PhraseLane{
               {bars[0]},
               PitchDomain::Concert,
               parsed("acciac(D5:1/8) [C4 E4 G4]:1/4 D4:1/4 E4:1/4 F4:1/4 | [G4 B4]:1/4 A4:1/4 B4:1/4 C5:1/4 | C5:1/2 D5:1/2 | E5:1/1")})});
    const auto at = [&](int bar, loia::i64 quarter = 0) { return MarkAnchor{.at = {bars[static_cast<loia::usize>(bar)], {quarter, 4}}}; };
    const auto point = [&](MarkBody body, MarkAnchor start, MarkScope scope = MarkScope::INSTRUMENT) {
        return Mark{.scope = scope, .start = loia::move(start), .body = loia::move(body)};
    };
    const auto line = [&](MarkBody body, MarkAnchor start, MarkAnchor end, MarkScope scope = MarkScope::INSTRUMENT) {
        return Mark{.scope = scope, .start = loia::move(start), .end = loia::move(end), .body = loia::move(body)};
    };
    auto grace = at(0);
    grace.grace = GraceAttachment{false, 0};
    auto upper = at(1);
    upper.note = 1;
    auto note = at(1, 1);
    note.note = 0;
    auto bar_end = at(3);
    bar_end.bar_end = true;
    auto barline = at(0, 4);
    const Mark written[] = {
        point(DynamicMark{"mf"}, at(0)),
        point(DynamicMark{"sfz", "subito"}, at(0, 1), MarkScope::VOICE),
        point(DynamicMark{"quasi niente"}, at(0, 2), MarkScope::STAFF),
        point(FermataMark{"fermataLongAbove"}, at(0, 3)),
        point(HarmonyMark{"Cm7"}, at(0)),
        point(TextMark{TextMark::Kind::EXPRESSION, "dolce"}, at(0, 1), MarkScope::STAFF),
        point(TextMark{TextMark::Kind::STAFF, "pizz. & arco"}, at(0, 2)),
        point(TextMark{TextMark::Kind::SYSTEM, "Tutti"}, at(1)),
        point(TextMark{TextMark::Kind::REHEARSAL, "A"}, at(2)),
        point(ArticulationMark{"articStaccatoAbove"}, at(0, 1)),
        point(ArticulationMark{"articAccentAbove"}, grace),
        point(ArticulationMark{"ornamentMordent", true}, at(0, 2)),
        point(LyricMark{0, "glo", "begin", Fraction{1, 4}}, at(0, 1)),
        point(LyricMark{1, "ria", "end"}, at(0, 2)),
        point(ArpeggioMark{"up"}, at(0)),
        point(TremoloMark{"r16"}, at(0, 3)),
        line(TremoloMark{"c16", true}, at(2), at(2, 2)),
        point(ClefMark{"F"}, at(1, 2)),
        point(BarlineMark{"double"}, barline),
        line(SlurMark{"down"}, at(0, 1), at(0, 3)),
        line(HairpinMark{"diminuendo", true, loia::String("calando")}, at(1), at(1, 3), MarkScope::STAFF),
        line(GlissandoMark{"wavy", "gliss."}, upper, note),
        line(TrillMark{"upprall"}, at(1, 2), at(1, 3)),
        line(OttavaMark{"8vb"}, at(2), at(3)),
        line(PedalMark{.end_hook = "hook_45"}, at(2), bar_end),
        line(TextLineMark{.begin_text = "rit.", .end_text = "a tempo", .begin_hook = "hook_90"}, at(0, 2), at(1)),
    };
    loia::Vec<Op> ops;
    for (const auto &mark : written) ops.emplace_back(AddMark{mark});
    const auto added = source->edit(Batch{loia::move(ops)}, EditOptions{});
    REQUIRE(added, "{}", added.error().message);
    REQUIRE(!added->rejection, "op {}: {}", added->rejection->op_index, added->rejection->error.message);
    for (const auto &result : added->ops) CHECK((!result.created.empty() && result.created.front().has_value()));

    // What was written is what a read reports, once each: body, scope and the kind's own anchors.
    const auto original = read_all(*source, 4);
    const auto read = marks_of(original, bars);
    for (const auto &mark : written) {
        const auto same = [&](const Mark &row) {
            // A pedal also reads the texts its style shows.
            const auto *pedal = loia::holds_alternative<PedalMark>(mark.body) ? loia::get_if<PedalMark>(&row.body) : nullptr;
            const bool body = pedal ? pedal->end_hook == "hook_45" && pedal->begin_text == "Ped." : row.body == mark.body;
            if (!body || row.start.at.offset != mark.start.at.offset || row.start.at.measure != mark.start.at.measure) return false;
            const bool scoped = mark_kind(mark.body).scoped && !loia::holds_alternative<TextMark>(mark.body);
            return (!scoped || row.scope == mark.scope) && row.start.grace.has_value() == mark.start.grace.has_value() &&
                   row.end.has_value() == mark.end.has_value();
        };
        CHECK(count_if_in(read, same) == 1u, "{} at {}", mark_kind(mark.body).kind, format_fraction(mark.start.at.offset));
    }
    const auto pedal = find_line(original.spanners, "Pedal");
    REQUIRE(pedal != original.spanners.end());
    CHECK((pedal->end->bar_end && pedal->end->at.offset == Fraction{1, 1}));
    const auto glissando = find_line(original.spanners, "Glissando");
    REQUIRE(glissando != original.spanners.end());
    CHECK((glissando->start.note == 1 && glissando->end->note == 0));

    // The read marks, without their ids, write the same score into an empty copy.
    auto clone = empty_bars(4);
    const auto clone_bars = *clone->measure_ids();
    write(*clone, phrase_of(original, clone_bars));
    const auto copy = read_all(*clone, 4);
    CHECK(print_window(copy).text == print_window(original).text);
    CHECK(marks_of(copy, bars) == read);
    // The pedal's own texts stay with its style: the copy is the same element, not a relabelled one.
    const auto exported = [](Document &document) {
        const auto bytes = document.export_score({.format = Format::MSCX});
        if (!bytes) loia::panic(bytes.error().message);
        return loia::String(reinterpret_cast<const char *>(bytes->data()), bytes->size());
    };
    const auto pedal_xml = [](const loia::String &xml) {
        const auto begin = xml.view().find("<Pedal>").value_or(0);
        return loia::String(xml.view().substr(begin, xml.view().find("</Pedal>", begin).value_or(begin) - begin));
    };
    CHECK(!pedal_xml(exported(*clone)).contains("beginText"), "{}", pedal_xml(exported(*clone)));
}

TEST("PhraseCodec/MarkVocabularyMatchesTheEngineTables") {
    const auto vocabulary = mark_vocabulary();
    loia::usize writable = 0;
    for (const auto &kind : vocabulary) {
        writable += kind.writable;
        CHECK(!kind.kind.empty());
        CHECK(kind.line == (kind.anchor_mode == MarkAnchorMode::LINE));
        CHECK((kind.kind == "tremolo") == (kind.anchor_mode == MarkAnchorMode::TREMOLO));
        for (const auto &field : kind.fields) {
            if (!kind.writable) continue;
            CHECK((field.kind == MarkFieldKind::BOOL) == (field.name == "niente"));
            CHECK((field.kind == MarkFieldKind::VERSE) == (field.name == "verse"));
            CHECK((field.kind == MarkFieldKind::FRACTION) == (field.name == "melisma_ticks"));
            CHECK((field.kind == MarkFieldKind::HOOK) == field.name.ends_with("_hook"));
            CHECK((field.kind == MarkFieldKind::TEXT) == field.name.ends_with("text"));
            for (const auto &alias : field.aliases) CHECK(mark_token(kind.kind, field.name, alias.alias) == alias.token);
            for (const auto token : field.tokens) CHECK(mark_token(kind.kind, field.name, token) == token);
            if (!field.fallback.empty() && !field.tokens.empty()) CHECK(mark_token(kind.kind, field.name, field.fallback).has_value());
        }
    }
    CHECK(vocabulary.size() == writable + 1);

    // The tables are written out for tools that have no engine; they must stay the engine's own.
    using engrave::score::PType;
    using engrave::score::TConv;
    const auto tokens = [&](loia::StrView kind, loia::StrView field) {
        for (const auto &spec : vocabulary)
            for (const auto &entry : spec.fields)
                if (spec.kind == kind && entry.name == field) return entry.tokens;
        return loia::Span<const loia::StrView>{};
    };
    const auto same = [](loia::Span<const loia::StrView> a, loia::Span<const loia::StrView> b) {
        if (a.size() != b.size()) return false;
        for (loia::usize i = 0; i < a.size(); ++i)
            if (a[i] != b[i]) return false;
        return true;
    };
    CHECK(same(tokens("dynamic", "value"), engrave::api::enum_tokens(PType::DYNAMIC_TYPE)));
    CHECK(same(tokens("clef", "clef"), engrave::api::enum_tokens(PType::CLEF_TYPE)));
    const auto each = [&](loia::StrView kind, loia::StrView field, auto engine_token) {
        const auto list = tokens(kind, field);
        CHECK(!list.empty(), "{}", kind);
        for (loia::usize i = 0; i < list.size(); ++i) CHECK(list[i] == engine_token(static_cast<int>(i)), "{} {}", kind, list[i]);
    };
    each("hairpin", "subtype", [](int i) { return engrave::api::hairpin_token(engrave::score::HairpinType(i)); });
    each("arpeggio", "subtype", [](int i) { return engrave::api::arpeggio_token(engrave::score::ArpeggioType(i)); });
    each("tremolo", "subtype", [](int i) { return TConv::to_xml(engrave::score::TremoloType(i)); });
    each("trill", "subtype", [](int i) { return TConv::to_xml(engrave::score::TrillType(i)); });
    each("lyric", "syllabic", [](int i) { return TConv::to_xml(engrave::score::LyricsSyllabic(i)); });
    each("ottava", "subtype", [](int i) { return loia::StrView(engrave::score::Ottava::ottava_type_name(engrave::score::OttavaType(i))); });
    each("text", "kind", [](int i) { return text_kind_token(TextMark::Kind(i)); });
    const auto barlines = engrave::api::enum_tokens(PType::BARLINE_TYPE);
    for (const auto token : tokens("barline", "subtype")) CHECK(loia::find(barlines.begin(), barlines.end(), token) != barlines.end());
    CHECK(mark_token("dynamic", "value", "sfz") == loia::StrView("sfz"));
    CHECK(mark_token("barline", "subtype", "final") == loia::StrView("end"));
    CHECK(!mark_token("hairpin", "subtype", "swell"));
    CHECK(mark_kind(MarkBody{ArticulationMark{"x", true}}).kind == "ornament");
    CHECK(mark_kind(MarkBody{TextLineMark{}}).element == "TextLine");
    CHECK(parse_text_kind("rehearsal_mark") == TextMark::Kind::REHEARSAL);
    CHECK(text_kind_token(TextMark::Kind::STAFF) == "staff_text");
    for (const auto &[token, kind] : grace_kind_tokens) CHECK((parse_grace_kind(token) == kind && grace_kind_token(kind) == token));
    CHECK((is_notehead_token("cross") && !is_notehead_token("moon") && !is_notehead_token("")));
    CHECK(format_fraction({6, 8}) == "3/4");
    CHECK(format_fraction({6, 8}, false) == "6/8");
    CHECK((parse_fraction("3/8") == Fraction{3, 8} && !parse_fraction("03/8") && !parse_fraction("1/0")));
    CHECK(format_spelled_pitch(*parse_spelled_pitch("Cbb-1")) == "Cbb-1");
    CHECK((parse_drum_key("d127")->key == 127 && !parse_drum_key("d128")));
}
