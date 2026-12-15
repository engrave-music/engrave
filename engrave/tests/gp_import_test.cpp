// Guitar Pro and PowerTab import of upstream's test data, through the library only.
//
//   engrave_gp_import_test --assets=<resources> [loia::test options]
//
// The library contract for bad input is a returned Error{InvalidInput}: the importer must
// neither crash nor hand back a document without a score.  Upstream's fixtures include
// deliberately malformed files (unknown headers and version strings, a MIDI channel out
// of range), so the test opens every score file of
// engrave/tests/io/guitarpro/data and requires exactly those to fail; every other
// file, the .gpx fixtures with their reference scores included, has to open.  The
// reference MSCX files in that directory are not inputs and are skipped.

#include <loia/macros/test.h>

import loia;
import loia.test;
import muse.global;
import engrave;
import engrave.engraving.types;
import engrave.fs;
import engrave.engraving.dom;
import engrave.iex.effects;
import engrave.iex.guitarpro;
import engrave.internal;
import engrave.test_core;

namespace {

auto &g_engine = engrave::test::core_env().engine;

constexpr loia::StrView score_extensions[] = {".gp", ".gp3", ".gp4", ".gp5", ".gpx", ".ptb"};

const auto malformed_fixtures = [] {
    const loia::String names[] = {
        "midi-channel-out-of-range.gp4",
        "unknown-header.gp4",
        "unknown-version-string.gp4",
        "unsupported-version.gp4",
    };
    return loia::FlatSet<loia::String>::from_span(names);
}();

loia::String test_data() {
    static const loia::String dir = engrave::fs::join(engrave::test::source_root(), "engrave/tests/io/guitarpro/data");
    return dir;
}

loia::Vec<loia::String> score_files() {
    loia::Vec<loia::String> files;
    const auto entries = engrave::fs::list_directory(test_data());
    if (!entries) return files;
    for (const auto &entry : *entries) {
        if (!engrave::fs::is_regular_file(entry.path)) continue;
        const loia::StrView ext = engrave::fs::extension(entry.path);
        const loia::Span<const loia::StrView> exts(score_extensions);
        if (loia::any_of(exts.begin(), exts.end(), [&](loia::StrView e) { return e == ext; })) files.push_back(entry.path);
    }
    loia::sort(files.begin(), files.end());
    return files;
}

// Chords without a note crash layout when reading first note.
loia::usize chords_without_notes(engrave::score::Score *score) {
    loia::usize count = 0;
    for (engrave::score::Measure *measure = score->first_measure(); measure; measure = measure->next_measure())
        for (engrave::score::Segment *segment = measure->first(); segment; segment = segment->next())
            for (engrave::score::EngravingItem *element : segment->elist())
                if (element && element->is_chord() && engrave::score::to_chord(element)->notes().empty()) ++count;
    return count;
}

engrave::score::Chord *chord_at(engrave::score::Measure *measure, const engrave::score::Fraction &tick, engrave::score::track_idx_t track) {
    using namespace engrave::score;
    Segment *seg = measure->find_segment(SegmentType::CHORD_REST, tick);
    return (seg && seg->element(track) && seg->element(track)->is_chord()) ? to_chord(seg->element(track)) : nullptr;
}

TEST("GuitarProImport/EveryTestDataFileOpensOrReturnsAnError") {
    const loia::Vec<loia::String> files = score_files();
    REQUIRE(files.size() >= 240u, "the Guitar Pro test data is missing under {}", test_data().c_str());

    loia::Vec<loia::String> errors;
    loia::FlatMap<loia::String, loia::String> rejected;
    loia::usize opened = 0;
    for (const loia::String &path : files) {
        const loia::StrView fname = engrave::fs::filename(path);
        const loia::String name(fname.data(), fname.size());
        INFO("{}", name);
        auto document = g_engine->open(path);
        if (!document) {
            errors.push_back(name + ": " + document.error().message.c_str());
            rejected.emplace(name, loia::String(document.error().message.data(), document.error().message.size()));
            continue;
        }
        ++opened;
        engrave::score::MasterScore *master = engrave::DocAccess::master_score(**document);
        REQUIRE(master != nullptr, "a document without a score");
        CHECK(master->first_measure() != nullptr, "a score without a measure");
        CHECK(!master->parts().empty(), "a score without a part");
        CHECK(chords_without_notes(master) == 0u, "an imported chord holds no note");
    }

    loia::println("Guitar Pro test data: {} score file(s), {} opened, {} returned an error", files.size(), opened, errors.size());
    for (const loia::String &line : errors) loia::println("  error {}", line);
    CHECK(opened > 0u);
    CHECK(opened + errors.size() == files.size());
    CHECK(errors.size() == malformed_fixtures.size());
    for (const auto &[name, message] : rejected) CHECK(malformed_fixtures.contains(name), "{} was rejected: {}", name, message);
    for (const loia::String &name : malformed_fixtures) CHECK(rejected.contains(name), "{} is malformed but opened", name);
}

// Tracks of the "Free time" staff texts, in score order.
loia::Vec<engrave::score::track_idx_t> free_time_tracks(engrave::score::Score *score) {
    loia::Vec<engrave::score::track_idx_t> tracks;
    for (engrave::score::Measure *measure = score->first_measure(); measure; measure = measure->next_measure())
        for (engrave::score::Segment *segment = measure->first(); segment; segment = segment->next())
            for (engrave::score::EngravingItem *item : segment->annotations())
                if (item->is_staff_text() && engrave::score::to_staff_text(item)->plain_text() == "Free time")
                    tracks.push_back(item->track());
    loia::sort(tracks.begin(), tracks.end());
    return tracks;
}

TEST("GuitarProImport/FreeTimeStateDoesNotLeakIntoTheNextImport") {
    // free-time.gp ends inside free time; a second import must mark its own start again.
    const loia::String path = engrave::fs::join(test_data(), "free-time.gp");
    for (int pass = 0; pass < 2; ++pass) {
        INFO("import {}", pass);
        auto document = g_engine->open(path);
        REQUIRE(document, "{}", document.error().message.c_str());
        CHECK(free_time_tracks(engrave::DocAccess::master_score(**document)) == loia::Vec<engrave::score::track_idx_t>::of(0u));
    }
}

TEST("GuitarProImport/FreeTimeMarksEveryStaff") {
    // Two staves, two free-time sections: each staff carries both marks.
    auto document = g_engine->open(engrave::fs::join(test_data(), "barline-last-measure.gp"));
    REQUIRE(document, "{}", document.error().message.c_str());
    CHECK(free_time_tracks(engrave::DocAccess::master_score(**document)) == loia::Vec<engrave::score::track_idx_t>::of(0u, 0u, 4u, 4u));
}

struct SlideImporter : engrave::io::guitarpro::GuitarPro3 {
    explicit SlideImporter(engrave::score::MasterScore *s) : GuitarPro3(s, 300) { slurs.resize(s->nstaves(), nullptr); }

    using GuitarPro::create_slide;
    using GuitarPro::create_slur;
    using GuitarPro::legato_slide;
    using GuitarPro::shift_slide;
};

TEST("GuitarProImport/CreateSlideFindsPreviousChordAcrossOtherTracksAndSkipsMissingStart") {
    using namespace engrave::score;
    constexpr loia::StrView xml = R"(<museScore version="4.60"><Score><Division>480</Division>
<Part><Staff id="1"/><Instrument id="g1"><trackName>Guitar 1</trackName><instrumentId>pluck.guitar</instrumentId></Instrument></Part>
<Part><Staff id="2"/><Instrument id="g2"><trackName>Guitar 2</trackName><instrumentId>pluck.guitar</instrumentId></Instrument></Part>
<Staff id="1"><Measure>
<voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><durationType>quarter</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>
<Chord><durationType>quarter</durationType><Note><pitch>67</pitch><tpc>15</tpc></Note></Chord>
<Rest><durationType>eighth</durationType></Rest><Chord><durationType>eighth</durationType><Note><pitch>69</pitch><tpc>17</tpc></Note></Chord></voice>
<voice><Rest><durationType>quarter</durationType></Rest><Rest><durationType>eighth</durationType></Rest>
<Chord><durationType>eighth</durationType><Note><pitch>52</pitch><tpc>18</tpc></Note></Chord><Rest><durationType>half</durationType></Rest></voice>
</Measure></Staff>
<Staff id="2"><Measure>
<voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig><Rest><durationType>quarter</durationType></Rest><Rest><durationType>eighth</durationType></Rest>
<Chord><durationType>eighth</durationType><Note><pitch>48</pitch><tpc>14</tpc></Note></Chord><Rest><durationType>half</durationType></Rest></voice>
<voice><Chord><durationType>half</durationType><Note><pitch>50</pitch><tpc>16</tpc></Note></Chord>
<Chord><durationType>quarter</durationType><Note><pitch>55</pitch><tpc>15</tpc></Note></Chord><Rest><durationType>quarter</durationType></Rest></voice>
</Measure></Staff></Score></museScore>)";

    auto opened = g_engine->open(loia::as_bytes(loia::Span<const char>(xml.data(), xml.size())));
    REQUIRE(opened, "{}", opened.error().message.c_str());
    MasterScore *master = engrave::DocAccess::master_score(**opened);
    REQUIRE(master != nullptr);
    Measure *measure = master->first_measure();
    REQUIRE(measure != nullptr);

    Chord *first_chord = chord_at(measure, Fraction(0, 1), 0);
    Chord *shift_start = chord_at(measure, Fraction(1, 4), 0);
    Chord *shift_end = chord_at(measure, Fraction(1, 2), 0);
    Chord *after_rest = chord_at(measure, Fraction(7, 8), 0);
    Chord *legato_start = chord_at(measure, Fraction(0, 1), 5);
    Chord *legato_end = chord_at(measure, Fraction(1, 2), 5);
    REQUIRE((first_chord && shift_start && shift_end && after_rest && legato_start && legato_end));

    REQUIRE(shift_end->segment()->prev1(SegmentType::CHORD_REST) != nullptr);
    CHECK(shift_end->segment()->prev1(SegmentType::CHORD_REST)->tick() == Fraction(3, 8));
    CHECK(shift_end->segment()->prev1(SegmentType::CHORD_REST)->element(0) == nullptr);
    CHECK(legato_end->segment()->prev1(SegmentType::CHORD_REST)->element(5) == nullptr);

    SlideImporter importer(master);
    importer.create_slide(SlideImporter::shift_slide, first_chord, 0);
    importer.create_slide(SlideImporter::legato_slide, first_chord, 0);
    importer.create_slide(SlideImporter::shift_slide, after_rest, 0);
    importer.create_slide(SlideImporter::legato_slide, after_rest, 0);
    CHECK(!first_chord->ends_note_anchored_line());
    CHECK(!after_rest->ends_note_anchored_line());
    CHECK(master->spanner().empty());

    importer.create_slide(SlideImporter::shift_slide, shift_end, 0);
    importer.create_slide(SlideImporter::legato_slide, legato_end, 1);

    REQUIRE(shift_end->up_note()->spanner_back().size() == 1u);
    auto *shift_gliss = to_glissando(shift_end->up_note()->spanner_back().front());
    CHECK(shift_gliss->start_element() == shift_start->up_note());
    CHECK(shift_gliss->end_element() == shift_end->up_note());
    CHECK(shift_gliss->glissando_shift());
    CHECK(shift_end->ends_note_anchored_line());

    REQUIRE(legato_end->up_note()->spanner_back().size() == 1u);
    auto *legato_gliss = to_glissando(legato_end->up_note()->spanner_back().front());
    CHECK(legato_gliss->start_element() == legato_start->up_note());
    CHECK(legato_gliss->end_element() == legato_end->up_note());
    CHECK(!legato_gliss->glissando_shift());
    CHECK(legato_end->ends_note_anchored_line());

    REQUIRE(master->spanner().size() == 1u);
    Spanner *slur = master->spanner().begin()->second;
    REQUIRE((slur && slur->is_slur()));
    CHECK(slur->start_element() == legato_start);
    CHECK(slur->end_element() == legato_end);

    importer.create_slur(true, 0, shift_start);
    importer.create_slide(SlideImporter::legato_slide, after_rest, 0);
    importer.create_slur(false, 0, shift_end);
    REQUIRE(master->spanner().size() == 2u);
    const auto open_slur = master->spanner().find(shift_start->tick().ticks());
    REQUIRE(open_slur != master->spanner().end());
    REQUIRE(open_slur->second->is_slur());
    CHECK(open_slur->second->start_element() == shift_start);
    CHECK(open_slur->second->end_element() == shift_end);
    CHECK(open_slur->second->tick2() == shift_end->tick());

    REQUIRE((*opened)->render({.format = engrave::RenderFormat::SVG}));
}

struct GpWriter {
    loia::Vec<loia::u8> bytes;

    void u8(loia::u8 v) { bytes.push_back(v); }

    template <typename... B>
    void put(B... v) {
        (u8(static_cast<loia::u8>(v)), ...);
    }

    void i32(loia::i32 v) {
        const auto u = static_cast<loia::u32>(v);
        for (int shift = 0; shift < 32; shift += 8) u8(static_cast<loia::u8>((u >> shift) & 0xffu));
    }

    template <typename... I>
    void i32s(I... v) {
        (i32(static_cast<loia::i32>(v)), ...);
    }

    void zeros(loia::usize n) { bytes.resize(bytes.size() + n, loia::u8{0}); }

    void delphi(loia::StrView s) {
        i32(static_cast<loia::i32>(s.size() + 1));
        u8(static_cast<loia::u8>(s.size()));
        for (unsigned char c : s) u8(c);
    }

    void pascal_fixed(loia::StrView s, loia::usize cap) {
        u8(static_cast<loia::u8>(s.size()));
        for (unsigned char c : s) u8(c);
        zeros(cap - s.size());
    }
};

// One beat of a single-note voice: string < 0 is a rest; grace_fret >= 0 encodes a GP3 grace-note slide.
struct GpBeat {
    loia::i8 len = 0; // -1 half, 0 quarter, 1 eighth
    int string = -1;
    int fret = 0;
    bool slide = false;
    int grace_fret = -1;
};

using Staves = loia::InitList<loia::InitList<GpBeat>>;

loia::Vec<loia::u8> build_gp_file(int ver, Staves g1, Staves g2, loia::StrView lyrics = {}) {
    const bool gp5 = ver == 5;
    const Staves *staves[] = {&g1, &g2};
    const int bars = static_cast<int>(g1.size());
    GpWriter w;
    w.pascal_fixed(ver == 3 ? "FICHIER GUITAR PRO v3.00" : (gp5 ? "FICHIER GUITAR PRO v5.00" : "FICHIER GUITAR PRO v4.00"), 30);
    for (int i = 0; i < (gp5 ? 9 : 8); ++i) w.delphi("");
    w.i32(0);
    if (!gp5) w.u8(0);
    if (ver >= 4) {
        w.i32s(lyrics.empty() ? 0 : 1, lyrics.empty() ? 0 : 1, lyrics.size());
        for (unsigned char c : lyrics) w.u8(c);
        w.zeros(32);
    }
    if (gp5) w.zeros(85);
    w.i32s(120, 0);
    if (ver >= 4) w.u8(0);
    for (int i = 0; i < 64; ++i) {
        w.i32(24);
        w.put(10, 8);
        w.zeros(6);
    }
    if (gp5) {
        w.bytes.resize(w.bytes.size() + 38, loia::u8{0xff});
        w.zeros(4);
    }
    w.i32s(bars, 2);

    for (int bar = 0; bar < bars; ++bar) {
        if (gp5 && bar > 0) w.u8(0);
        w.u8(bar == 0 ? 0x03 : 0x00);
        if (bar == 0) w.put(4, 4);
        if (gp5) w.zeros(bar == 0 ? 6 : 2);
    }
    for (int staff = 0; staff < 2; ++staff) {
        w.zeros(gp5 ? 2 : 1);
        w.pascal_fixed(staff == 0 ? "Guitar 1" : "Guitar 2", 40);
        w.i32s(6, 64, 59, 55, 50, 45, 40, 0, 1, staff + 1, staff + 1, 24, 0, 0);
        if (gp5) w.zeros(44);
    }
    if (gp5) w.zeros(2);

    for (int bar = 0; bar < bars; ++bar) {
        for (int staff = 0; staff < 2; ++staff) {
            const auto &beats = staves[staff]->begin()[bar];
            w.i32(static_cast<loia::i32>(beats.size()));
            for (const GpBeat &b : beats) {
                w.put(0, b.len);
                if (b.string < 0) {
                    w.u8(0);
                } else {
                    const bool has_fx = b.slide || b.grace_fret >= 0;
                    w.put(1u << (6 - b.string), has_fx ? 0x28 : 0x20, 1, b.fret);
                    if (gp5) w.u8(0);
                    if (ver == 3 && b.slide)
                        w.u8(0x04);
                    else if (ver == 3 && b.grace_fret >= 0)
                        w.put(0x10, b.grace_fret, 6, 1, 1);
                    else if (ver >= 4 && b.slide)
                        w.put(0, 0x08, 1);
                }
                if (gp5) w.zeros(2);
            }
            if (gp5) {
                w.i32(1);
                w.u8(0x40);
                w.zeros(bar != bars - 1 || staff != 1 ? 6 : 5);
            }
        }
    }
    return loia::move(w.bytes);
}

loia::Vec<loia::u8> slide_file(int ver, loia::StrView lyrics = {}) {
    return build_gp_file(ver,
                         {{{0, 2, 2, true}, {0}, {0, 2, 4}, {0, 1, 5, true}},
                          {{0, 1, 7}, {0, 0, 1, true}, {0, 3, 2}, {0, 0, 3}},
                          {{0, 4, 5, true}, {0, 3, 1}, {0, 2, 1}, {0, 4, 7}}},
                         {{{1, 2, 9}, {1, 2, 9}, {0, 2, 9}}, {}, {}}, lyrics);
}

TEST("GuitarProImport/GP3SlidesImportAcrossInterveningStaffGraceNoteAndMissingPartner") {
    using namespace engrave::score;
    // Staff 1: beat 0 slide -> beat 1 across Staff 2's 1/8 note; beat 2 grace-note slide from fret 5; beat 3 unmatched slide.
    const auto gp3 = build_gp_file(3, {{{0, 0, 3, true}, {0, 0, 5}, {0, 0, 7, false, 5}, {0, 0, 8, true}}}, {{{1, 1, 1}, {1, 1, 3}}});

    auto opened = g_engine->open(gp3);
    REQUIRE(opened, "{}", opened.error().message.c_str());
    MasterScore *master = engrave::DocAccess::master_score(**opened);
    REQUIRE(master != nullptr);
    Measure *measure = master->first_measure();
    REQUIRE(measure != nullptr);

    Chord *beat0 = chord_at(measure, Fraction(0, 1), 0);
    Chord *beat1 = chord_at(measure, Fraction(1, 4), 0);
    Chord *beat2 = chord_at(measure, Fraction(1, 2), 0);
    Chord *beat3 = chord_at(measure, Fraction(3, 4), 0);
    Chord *staff2_intervening = chord_at(measure, Fraction(1, 8), 4);
    REQUIRE((beat0 && beat1 && beat2 && beat3 && staff2_intervening));

    REQUIRE(beat1->up_note()->spanner_back().size() == 1u);
    auto *inter_staff_gliss = to_glissando(beat1->up_note()->spanner_back().front());
    CHECK(inter_staff_gliss->start_element() == beat0->up_note());
    CHECK(inter_staff_gliss->end_element() == beat1->up_note());
    CHECK(beat1->ends_note_anchored_line());

    REQUIRE(beat2->grace_notes().size() == 1u);
    Chord *grace_chord = beat2->grace_notes().front();
    REQUIRE(grace_chord->notes().size() == 1u);
    Note *grace_note = grace_chord->notes().front();
    REQUIRE(beat2->up_note()->spanner_back().size() == 1u);
    auto *grace_gliss = to_glissando(beat2->up_note()->spanner_back().front());
    CHECK(grace_gliss->start_element() == grace_note);
    CHECK(grace_gliss->end_element() == beat2->up_note());
    CHECK(!grace_chord->ends_note_anchored_line());
    CHECK(beat2->ends_note_anchored_line());

    CHECK(beat3->up_note()->spanner_for().empty());
    CHECK(beat3->up_note()->spanner_back().empty());
    CHECK(!beat3->ends_note_anchored_line());
    REQUIRE((*opened)->render({.format = engrave::RenderFormat::SVG}));
}

loia::Vec<loia::String> glissandi(engrave::score::Score *score) {
    using namespace engrave::score;
    loia::Vec<loia::String> rows;
    for (Segment *seg = score->first_segment(SegmentType::CHORD_REST); seg; seg = seg->next1(SegmentType::CHORD_REST)) {
        for (EngravingItem *el : seg->elist()) {
            if (!el || !el->is_chord()) continue;
            for (Note *note : to_chord(el)->notes()) {
                for (Spanner *sp : note->spanner_for()) {
                    if (!sp->is_glissando() || !sp->end_element() || !sp->end_element()->is_note()) continue;
                    const Note *end = to_note(sp->end_element());
                    const auto &backs = end->spanner_back();
                    CHECK(loia::count(backs.begin(), backs.end(), sp) == 1);
                    rows.push_back(loia::format("{} {} s{} f{} -> {} {} s{} f{}", note->track(), note->tick().ticks(), note->string(),
                                                note->fret(), end->track(), end->tick().ticks(), end->string(), end->fret()));
                }
            }
        }
    }
    loia::sort(rows.begin(), rows.end());
    return rows;
}

void expect_slide_layout(engrave::score::MasterScore *master) {
    using namespace engrave::score;
    auto cr_at = [&](int ticks, track_idx_t track) -> ChordRest * {
        Segment *seg = master->tick2segment(Fraction::from_ticks(ticks), true, SegmentType::CHORD_REST);
        return seg ? seg->cr(track) : nullptr;
    };
    ChordRest *rest = cr_at(480, 0);
    REQUIRE((rest && rest->is_rest()));
    ChordRest *other = cr_at(480, 4);
    REQUIRE((other && other->is_chord()));
    CHECK(to_chord(other)->up_note()->string() == 2);
    ChordRest *first = cr_at(0, 0);
    REQUIRE((first && first->is_chord()));
    CHECK(to_chord(first)->up_note()->string() == 2);
    CHECK(to_chord(first)->up_note()->fret() == 2);
}

TEST("GuitarProImport/GP4ShiftSlidesReachTheNextTwoChordsOnTheirStringAndTrack") {
    auto opened = g_engine->open(slide_file(4));
    REQUIRE(opened, "{}", opened.error().message.c_str());
    engrave::score::MasterScore *master = engrave::DocAccess::master_score(**opened);
    REQUIRE(master != nullptr);
    expect_slide_layout(master);
    const loia::Vec<loia::String> expected =
        loia::Vec<loia::String>::of("0 0 s2 f2 -> 0 960 s2 f4", "0 1440 s1 f5 -> 0 1920 s1 f7", "0 2400 s0 f1 -> 0 3360 s0 f3");
    CHECK(glissandi(master) == expected);
    REQUIRE((*opened)->render({.format = engrave::RenderFormat::SVG}));
}

TEST("GuitarProImport/GP5ShiftSlidesReachTheNextChordOnTheirStringAndTrack") {
    auto opened = g_engine->open(slide_file(5));
    REQUIRE(opened, "{}", opened.error().message.c_str());
    engrave::score::MasterScore *master = engrave::DocAccess::master_score(**opened);
    REQUIRE(master != nullptr);
    expect_slide_layout(master);
    const loia::Vec<loia::String> expected = loia::Vec<loia::String>::of("0 0 s2 f2 -> 0 960 s2 f4", "0 1440 s1 f5 -> 0 1920 s1 f7",
                                                                         "0 2400 s0 f1 -> 0 3360 s0 f3", "0 3840 s4 f5 -> 0 5280 s4 f7");
    CHECK(glissandi(master) == expected);
    REQUIRE((*opened)->render({.format = engrave::RenderFormat::SVG}));
}

TEST("GuitarProImport/GP5LyricsWithCrLfAndDoubleSpacesPreserveBeatAlignment") {
    using namespace engrave::score;
    auto opened = g_engine->open(slide_file(5, "foo\r\nbar  baz"));
    REQUIRE(opened, "{}", opened.error().message.c_str());
    MasterScore *master = engrave::DocAccess::master_score(**opened);
    REQUIRE(master != nullptr);

    loia::Vec<loia::Pair<int, loia::String>> placed;
    for (Segment *seg = master->first_segment(SegmentType::CHORD_REST); seg; seg = seg->next1(SegmentType::CHORD_REST)) {
        ChordRest *cr = seg->cr(0);
        if (!cr || !cr->is_chord()) continue;
        for (const Lyrics *lyric : cr->lyrics()) {
            const loia::String text = lyric->plain_text();
            placed.emplace_back(seg->tick().ticks(), loia::String(text.data(), text.size()));
        }
    }
    using Placed = loia::Pair<int, loia::String>;
    const auto expected =
        loia::Vec<Placed>::of(Placed{0, "foo"}, Placed{960, ""}, Placed{1440, "bar"}, Placed{1920, ""}, Placed{2400, "baz"});
    CHECK(placed == expected);
    REQUIRE((*opened)->render({.format = engrave::RenderFormat::SVG}));
}

loia::Vec<loia::u8> make_gp7_archive(loia::StrView gpif) {
    engrave::base::io::Buffer buf;
    buf.open(engrave::base::io::IODevice::WRITE_ONLY);
    {
        engrave::base::ZipWriter writer(&buf);
        constexpr loia::StrView version = "7.0";
        writer.add_file("VERSION", loia::Span<const loia::u8>(reinterpret_cast<const loia::u8 *>(version.data()), version.size()));
        writer.add_file("Content/score.gpif", loia::Span<const loia::u8>(reinterpret_cast<const loia::u8 *>(gpif.data()), gpif.size()));
        writer.close();
    }
    return buf.data();
}

loia::String minimal_gp7_xml(loia::StrView time_text, loia::StrView fermata_offset = {}) {
    loia::String xml = R"(<?xml version="1.0" encoding="utf-8"?><GPIF><GPVersion>7</GPVersion><GPRevision>12017</GPRevision>
<Encoding><EncodingDescription>GP7</EncodingDescription></Encoding><Score><Title><![CDATA[]]></Title></Score>
<MasterTrack><Tracks>0</Tracks><Automations><Automation><Type>Tempo</Type><Linear>false</Linear><Bar>0</Bar><Position>0</Position><Value>120 2</Value></Automation></Automations></MasterTrack>
<Tracks><Track id="0"><Name><![CDATA[Guitar]]></Name><ShortName><![CDATA[Gt]]></ShortName>
<InstrumentSet><Name>Electric Guitar</Name><Type>electricGuitar</Type><LineCount>5</LineCount></InstrumentSet>
<Transpose><Chromatic>0</Chromatic><Octave>-1</Octave></Transpose>
<Staves><Staff><Properties><Property name="Tuning"><Pitches>40 45 50 55 59 64</Pitches></Property></Properties></Staff></Staves>
</Track></Tracks>
<MasterBars><MasterBar><Key><AccidentalCount>0</AccidentalCount><Mode>Major</Mode></Key><Time>)";
    xml += time_text;
    xml += "</Time>";
    if (!fermata_offset.empty()) {
        xml += "<Fermatas><Fermata><Type>Medium</Type><Offset>";
        xml += fermata_offset;
        xml += "</Offset><Length>1</Length></Fermata></Fermatas>";
    }
    xml += R"(<Bars>0</Bars></MasterBar></MasterBars>
<Bars><Bar id="0"><Clef>G2</Clef><Voices>0 -1 -1 -1</Voices></Bar></Bars>
<Voices><Voice id="0"><Beats>0</Beats></Voice></Voices>
<Beats><Beat id="0"><Dynamic>MF</Dynamic><Rhythm ref="0"/><Notes>0</Notes></Beat></Beats>
<Notes><Note id="0"><Properties><Property name="Fret"><Fret>0</Fret></Property><Property name="Midi"><Number>64</Number></Property><Property name="String"><String>5</String></Property></Properties></Note></Notes>
<Rhythms><Rhythm id="0"><NoteValue>Whole</NoteValue></Rhythm></Rhythms></GPIF>)";
    return xml;
}

TEST("GuitarProImport/GP7MalformedTimeSignatureAndFermataOffsetReturnInvalidInput") {
    const auto valid_bytes = make_gp7_archive(minimal_gp7_xml("4/4", "0/1"));
    auto valid = g_engine->open(valid_bytes.span(), {.format = engrave::Format::GUITAR_PRO});
    REQUIRE(valid, "{}", valid.error().message.c_str());

    constexpr loia::Pair<loia::StrView, loia::StrView> bad_cases[] = {{"4", ""}, {"4/0", ""}, {"4/4", "1"}, {"4/4", "1/0"}};
    for (const auto &[time_sig, fermata_off] : bad_cases) {
        const auto bytes = make_gp7_archive(minimal_gp7_xml(time_sig, fermata_off));
        auto res = g_engine->open(bytes.span(), {.format = engrave::Format::GUITAR_PRO});
        REQUIRE(!res);
        CHECK(res.error().code == engrave::ErrorCode::INVALID_INPUT);
    }
}

void append_i32_le(loia::Vec<loia::u8> &out, loia::i32 value) {
    const auto u = static_cast<loia::u32>(value);
    out.push_back(static_cast<loia::u8>(u & 0xFFu));
    out.push_back(static_cast<loia::u8>((u >> 8) & 0xFFu));
    out.push_back(static_cast<loia::u8>((u >> 16) & 0xFFu));
    out.push_back(static_cast<loia::u8>((u >> 24) & 0xFFu));
}

void append_empty_delphi_string(loia::Vec<loia::u8> &out) {
    append_i32_le(out, 1);
    out.push_back(0);
}

loia::Vec<loia::u8> make_gp5_header_prefix() {
    loia::Vec<loia::u8> out;
    constexpr loia::StrView ver = "FICHIER GUITAR PRO v5.10";
    out.push_back(static_cast<loia::u8>(ver.size()));
    for (char ch : ver) {
        out.push_back(static_cast<loia::u8>(ch));
    }
    while (out.size() < 31) {
        out.push_back(0);
    }
    // title, subtitle, artist, album, composer, poet, copyright, transcriber, instructions
    for (int i = 0; i < 9; ++i) {
        append_empty_delphi_string(out);
    }
    return out;
}

TEST("GuitarProImport/GP5TruncatedCommentCountAndInvalidStaffCountFailCleanly") {
    // P1-1: Huge comment count immediately before EOF must stop without OOM or appending empty records.
    {
        auto bytes = make_gp5_header_prefix();
        append_i32_le(bytes, 0x7FFFFFFF);
        auto res = g_engine->open(bytes.span(), {.format = engrave::Format::GUITAR_PRO});
        REQUIRE(!res);
        CHECK(res.error().code == engrave::ErrorCode::INVALID_INPUT);
    }

    // P1-2: Invalid staff count (0) in GP5 must abort via init_dynamics() without reaching measure lookup.
    {
        auto bytes = make_gp5_header_prefix();
        append_i32_le(bytes, 0); // 0 comments
        // read_lyrics(): lyric_track(4) + from_beat(4) + word_pascal(4) + 4 * (int(4) + word_pascal(4))
        for (int i = 0; i < 11; ++i) {
            append_i32_le(bytes, 0);
        }
        // read_page_setup() for v5.10: skip(49) + 11 * (skip(4) + byte_pascal_string(len 0))
        for (int i = 0; i < 49; ++i) {
            bytes.push_back(0);
        }
        for (int i = 0; i < 11; ++i) {
            append_i32_le(bytes, 0);
            bytes.push_back(0);
        }
        append_i32_le(bytes, 120); // tempo
        bytes.push_back(0);        // version > 500 skip(1)
        append_i32_le(bytes, 0);   // key
        bytes.push_back(0);        // octave
        // read_channels(): gp_max_track_number * 2 channels * 12 bytes
        for (int i = 0; i < engrave::io::guitarpro::gp_max_track_number * 2 * 12; ++i) {
            bytes.push_back(0);
        }
        // articulations: 19 loia::u16 entries; set entry 0 to measure 1 to guard against null deref if control kept going
        bytes.push_back(1);
        bytes.push_back(0);
        for (int i = 1; i < 19; ++i) {
            bytes.push_back(0xFF);
            bytes.push_back(0xFF);
        }
        append_i32_le(bytes, 0); // skip(4)
        append_i32_le(bytes, 1); // measures = 1
        append_i32_le(bytes, 0); // staves = 0 -> init_dynamics() must fail

        auto res = g_engine->open(bytes.span(), {.format = engrave::Format::GUITAR_PRO});
        REQUIRE(!res);
        CHECK(res.error().code == engrave::ErrorCode::INVALID_INPUT);
    }
}

TEST("GuitarProImport/GP7SkipMissingRhythmAndMissingBarPreservesTrackAlignment") {
    using namespace engrave::io;

    const auto skip_handler = [](const OnImportDiagnostic::Request &) noexcept { return ImportRecovery::Skip; };

    // P1-3: Beat with unresolved rhythm ref or omitted Rhythm must abort by default and safely skip when Skip is chosen.
    for (const loia::StrView beat_xml : {
             loia::StrView(R"(<Beat id="0"><Dynamic>MF</Dynamic><Rhythm ref="999"/><Notes>0</Notes></Beat>)"),
             loia::StrView(R"(<Beat id="0"><Dynamic>MF</Dynamic><Notes>0</Notes></Beat>)"),
         }) {
        loia::String xml = minimal_gp7_xml("4/4", "");
        const loia::String target = R"(<Beat id="0"><Dynamic>MF</Dynamic><Rhythm ref="0"/><Notes>0</Notes></Beat>)";
        const auto pos = xml.find(target);
        REQUIRE(pos);
        xml = xml.substr(0, *pos) + beat_xml + xml.substr(*pos + target.size());

        const auto bytes = make_gp7_archive(xml);
        const auto default_res = g_engine->open(bytes.span(), {.format = engrave::Format::GUITAR_PRO});
        REQUIRE(!default_res);
        CHECK(default_res.error().code == engrave::ErrorCode::INVALID_INPUT);

        loia::EffectScope<OnImportDiagnostic> scope(skip_handler);
        const auto skip_res = g_engine->open(bytes.span(), {.format = engrave::Format::GUITAR_PRO});
        REQUIRE(skip_res, "{}", skip_res.error().message.c_str());
    }

    // P1-4: Two-track GP7 with missing Bar ID on track 0 must preserve track 1 alignment when Skip is chosen.
    const loia::String two_track_xml = R"(<?xml version="1.0" encoding="utf-8"?>
<GPIF><GPVersion>7.5.0</GPVersion><Score><Title>T</Title></Score>
<MasterTrack><Tracks>0 1</Tracks><Automations><Automation><Type>Tempo</Type><Linear>false</Linear><Bar>0</Bar><Position>0</Position><Value>120 2</Value></Automation></Automations></MasterTrack>
<Tracks>
<Track id="0"><Name><![CDATA[Guitar 1]]></Name><ShortName><![CDATA[G1]]></ShortName>
<InstrumentSet><Name>Electric Guitar</Name><Type>electricGuitar</Type><LineCount>5</LineCount></InstrumentSet>
<Transpose><Chromatic>0</Chromatic><Octave>-1</Octave></Transpose>
<Staves><Staff><Properties><Property name="Tuning"><Pitches>40 45 50 55 59 64</Pitches></Property></Properties></Staff></Staves>
</Track>
<Track id="1"><Name><![CDATA[Guitar 2]]></Name><ShortName><![CDATA[G2]]></ShortName>
<InstrumentSet><Name>Electric Guitar</Name><Type>electricGuitar</Type><LineCount>5</LineCount></InstrumentSet>
<Transpose><Chromatic>0</Chromatic><Octave>-1</Octave></Transpose>
<Staves><Staff><Properties><Property name="Tuning"><Pitches>40 45 50 55 59 64</Pitches></Property></Properties></Staff></Staves>
</Track>
</Tracks>
<MasterBars><MasterBar><Key><AccidentalCount>0</AccidentalCount><Mode>Major</Mode></Key><Time>4/4</Time><Bars>999 1</Bars></MasterBar></MasterBars>
<Bars><Bar id="1"><Clef>G2</Clef><Voices>0 -1 -1 -1</Voices></Bar></Bars>
<Voices><Voice id="0"><Beats>0</Beats></Voice></Voices>
<Beats><Beat id="0"><Dynamic>MF</Dynamic><Rhythm ref="0"/><Notes>0</Notes></Beat></Beats>
<Notes><Note id="0"><Properties><Property name="Fret"><Fret>0</Fret></Property><Property name="Midi"><Number>64</Number></Property><Property name="String"><String>5</String></Property></Properties></Note></Notes>
<Rhythms><Rhythm id="0"><NoteValue>Whole</NoteValue></Rhythm></Rhythms></GPIF>)";

    const auto two_track_bytes = make_gp7_archive(two_track_xml);
    const auto default_two = g_engine->open(two_track_bytes.span(), {.format = engrave::Format::GUITAR_PRO});
    REQUIRE(!default_two);
    CHECK(default_two.error().code == engrave::ErrorCode::INVALID_INPUT);

    loia::EffectScope<OnImportDiagnostic> scope(skip_handler);
    auto skip_two = g_engine->open(two_track_bytes.span(), {.format = engrave::Format::GUITAR_PRO});
    REQUIRE(skip_two, "{}", skip_two.error().message.c_str());

    engrave::score::MasterScore *master = engrave::DocAccess::master_score(**skip_two);
    REQUIRE(master != nullptr);
    REQUIRE(master->nstaves() == 2u);
    const engrave::score::Measure *m = master->first_measure();
    REQUIRE(m != nullptr);

    loia::usize staff0_chords = 0;
    loia::usize staff1_chords = 0;
    for (engrave::score::Segment *seg = m->first(engrave::score::SegmentType::CHORD_REST); seg;
         seg = seg->next(engrave::score::SegmentType::CHORD_REST)) {
        if (auto *e0 = seg->element(0); e0 && e0->is_chord()) {
            ++staff0_chords;
        }
        if (auto *e1 = seg->element(engrave::score::voices); e1 && e1->is_chord()) {
            ++staff1_chords;
        }
    }
    CHECK(staff0_chords == 0u);
    CHECK(staff1_chords == 1u);
}

} // namespace
