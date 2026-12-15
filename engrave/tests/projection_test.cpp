// SPDX-License-Identifier: GPL-3.0-only

#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave;
import engrave.api.internal;
import engrave.fs;
import engrave.score.types;
import engrave.score.dom;
import engrave.score.editing;
import engrave.score.semantic;
import engrave.test_core;
import engrave.test_music_api;
import engrave.test_source;

using namespace engrave;
using namespace music_api_test;
namespace sem = engrave::score::semantic;

namespace {

loia::StrView mark_selector_type(const MarkPayload &payload) noexcept {
    return loia::visit(
        [](const auto &mark) -> loia::StrView {
            using M = loia::remove_cvref_t<decltype(mark)>;
            if constexpr (loia::SameAs<M, DynamicMark>)
                return "dynamic";
            else if constexpr (loia::SameAs<M, FermataMark>)
                return "fermata";
            else if constexpr (loia::SameAs<M, HarmonyMark>)
                return "harmony";
            else if constexpr (loia::SameAs<M, TextMark>) {
                switch (mark.kind) {
                    case TextMark::Kind::EXPRESSION: return "expression";
                    case TextMark::Kind::STAFF: return "staff_text";
                    case TextMark::Kind::SYSTEM: return "system_text";
                    case TextMark::Kind::REHEARSAL: return "rehearsal_mark";
                }
                return "text";
            } else if constexpr (loia::SameAs<M, ArticulationMark>)
                return mark.ornament ? "ornament" : "articulation";
            else if constexpr (loia::SameAs<M, LyricMark>)
                return "lyric";
            else if constexpr (loia::SameAs<M, ArpeggioMark>)
                return "arpeggio";
            else if constexpr (loia::SameAs<M, TremoloMark>)
                return "tremolo";
            else if constexpr (loia::SameAs<M, ClefMark>)
                return "clef";
            else if constexpr (loia::SameAs<M, BarlineMark>)
                return "barline";
        },
        payload);
}

struct MarkBucketKey {
    loia::i32 measure_index;
    loia::i64 offset_num;
    loia::i64 offset_den;
    loia::i32 staff;
    loia::i32 voice;
    loia::String type;

    friend bool operator==(const MarkBucketKey &, const MarkBucketKey &) noexcept = default;
};

struct MarkBucketKeyHash {
    using is_avalanching = void;

    loia::u64 operator()(const MarkBucketKey &k) const noexcept {
        loia::u64 h = loia::Hash<loia::i32>{}(k.measure_index);
        h = loia::hash_combine(h, loia::Hash<loia::i64>{}(k.offset_num));
        h = loia::hash_combine(h, loia::Hash<loia::i64>{}(k.offset_den));
        h = loia::hash_combine(h, loia::Hash<loia::i32>{}(k.staff));
        h = loia::hash_combine(h, loia::Hash<loia::i32>{}(k.voice));
        h = loia::hash_combine(h, loia::Hash<loia::String>{}(k.type));
        return h;
    }
};

void verify_all_read_marks_resolve_via_element_at(Document &doc, loia::StrView label) {
    auto &master = read_test::master_of(doc);
    const int nmeasures = static_cast<int>(master.nmeasures());
    REQUIRE(nmeasures > 0, "{}", label);
    const auto window = doc.read_music({.first_measure = 0, .measure_count = loia::min(nmeasures, 64), .clamp_to_score_end = true});
    REQUIRE(window, "{}: {}", label, window.error().message);

    loia::HashMap<MarkBucketKey, loia::i32, MarkBucketKeyHash> type_counts;
    loia::HashMap<MarkBucketKey, loia::i32, MarkBucketKeyHash> generic_text_counts;
    loia::usize checked = 0;

    for (const auto &bar : window->measures) {
        auto *measure = master.cr_measure(bar.measure.index);
        REQUIRE(measure != nullptr, "{} measure {}", label, bar.measure.index);
        for (const auto &mark : bar.markings) {
            if (!mark.id) continue;
            const loia::StrView type = mark_selector_type(mark.payload);
            const loia::i32 staff = mark.staff >= 0 ? mark.staff : 0;
            const loia::i32 voice = mark.attachment && mark.voice >= 0 ? mark.voice : 0;
            const MarkBucketKey bucket{bar.measure.index, mark.offset.num, mark.offset.den, staff, voice, loia::String(type)};
            const loia::i32 index = type_counts[bucket]++;

            ElementAt selector{
                .at = {bar.measure.index, staff, voice, mark.offset},
                .offset_explicit = true,
                .type = loia::String(type),
                .index = index,
            };
            const auto resolved = engrave::api::element_at(*measure, selector, engrave::api::Selector::ELEMENT, PitchDomain::Concert);
            REQUIRE(resolved, "{} m={} type='{}' idx={}: {}", label, bar.measure.index, type, index, resolved.error().message);
            CHECK(from_engine((*resolved)->eid()) == *mark.id, "{} m={} type='{}' idx={}", label, bar.measure.index, type, index);
            ++checked;

            // Also verify generic "text" selector ordering matches read_music order for text marks.
            if (loia::holds_alternative<TextMark>(mark.payload) && !(mark.scope == MarkScope::SYSTEM && staff > 0)) {
                const MarkBucketKey text_bucket{bar.measure.index, mark.offset.num, mark.offset.den, staff, 0, loia::String("text")};
                const loia::i32 text_index = generic_text_counts[text_bucket]++;
                ElementAt text_selector{
                    .at = {bar.measure.index, staff, 0, mark.offset},
                    .offset_explicit = true,
                    .type = loia::String("text"),
                    .index = text_index,
                };
                const auto resolved_text =
                    engrave::api::element_at(*measure, text_selector, engrave::api::Selector::ELEMENT, PitchDomain::Concert);
                REQUIRE(resolved_text, "{} m={} generic text idx={}: {}", label, bar.measure.index, text_index,
                        resolved_text.error().message);
                CHECK(from_engine((*resolved_text)->eid()) == *mark.id, "{} m={} generic text idx={}", label, bar.measure.index,
                      text_index);
            }
        }
    }
    CHECK(checked > 0, "expected marks in {}", label);
}

constexpr loia::StrView multi_mark_order_fixture = R"(<museScore version="5.00"><Score><Division>480</Division>
<Part id="1"><Staff/><Staff/><trackName>Piano</trackName><Instrument id="piano"/></Part>
<Staff id="1"><Measure><voice>
<Dynamic><eid>M_A</eid><subtype>pp</subtype></Dynamic>
<Dynamic><eid>M_B</eid><subtype>mf</subtype><voiceAssignment>allInStaff</voiceAssignment></Dynamic>
<Expression><eid>M_C</eid><text>dolce</text><voiceAssignment>allInInstrument</voiceAssignment></Expression>
<Expression><eid>M_D</eid><text>cantabile</text><voiceAssignment>allInStaff</voiceAssignment></Expression>
<StaffText><eid>M_E</eid><text>pizz.</text></StaffText>
<StaffText><eid>M_F</eid><text>arco</text></StaffText>
<SystemText><eid>M_G</eid><text>Allegro</text></SystemText>
<RehearsalMark><eid>M_H</eid><text>A</text></RehearsalMark>
<Chord><eid>M_I</eid><durationType>whole</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note>
<Articulation><eid>M_J</eid><subtype>articStaccatoAbove</subtype></Articulation>
<Articulation><eid>M_K</eid><subtype>articAccentAbove</subtype></Articulation>
<Lyrics><eid>M_L</eid><no>2</no><text>two</text></Lyrics>
<Lyrics><eid>M_M</eid><no>0</no><text>zero</text></Lyrics>
<Lyrics><eid>M_N</eid><no>1</no><text>one</text></Lyrics>
</Chord>
</voice><voice>
<Dynamic><eid>M_O</eid><subtype>sfz</subtype><voiceAssignment>currentVoiceOnly</voiceAssignment></Dynamic>
<Expression><eid>M_P</eid><text>marcato</text><voiceAssignment>currentVoiceOnly</voiceAssignment></Expression>
<Chord><durationType>whole</durationType><Note><pitch>67</pitch><tpc>15</tpc></Note></Chord>
</voice></Measure></Staff>
<Staff id="2"><Measure><voice>
<StaffText><eid>M_Q</eid><text>legato</text></StaffText>
<Chord><durationType>whole</durationType><Note><pitch>48</pitch><tpc>14</tpc></Note></Chord>
</voice></Measure></Staff>
</Score></museScore>)";

constexpr loia::StrView ottava_linked_tab_fixture = R"(<museScore version="5.00"><Score><eid>A_A</eid><Division>480</Division>
<Part id="1">
<Staff><eid>S_A</eid><StaffType group="pitched"><name>stdNormal</name></StaffType></Staff>
<Staff><eid>S_B</eid><linkedTo>S_A</linkedTo><StaffType group="tablature"><name>tab6StrCommon</name><lines>6</lines></StaffType></Staff>
<trackName>Guitar</trackName>
<Instrument id="guitar-nylon"><trackName>Classical Guitar</trackName>
<StringData><frets>19</frets><string>40</string><string>45</string><string>50</string><string>55</string><string>59</string><string>64</string></StringData>
</Instrument></Part>
<Staff id="1"><Measure><voice>
<TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><eid>C_A</eid><durationType>quarter</durationType><Note><eid>T_A</eid><pitch>64</pitch><tpc>18</tpc><fret>0</fret><string>0</string></Note></Chord>
<Chord><eid>C_B</eid><durationType>quarter</durationType><Note><eid>T_B</eid><pitch>67</pitch><tpc>15</tpc><fret>3</fret><string>0</string></Note></Chord>
<Rest><durationType>half</durationType></Rest>
</voice></Measure></Staff>
<Staff id="2"><Measure><voice>
<TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><eid>C_C</eid><linkedTo>C_A</linkedTo><durationType>quarter</durationType><Note><eid>T_C</eid><linkedTo>T_A</linkedTo><pitch>64</pitch><tpc>18</tpc><fret>0</fret><string>0</string></Note></Chord>
<Chord><eid>C_D</eid><linkedTo>C_B</linkedTo><durationType>quarter</durationType><Note><eid>T_D</eid><linkedTo>T_B</linkedTo><pitch>67</pitch><tpc>15</tpc><fret>3</fret><string>0</string></Note></Chord>
<Rest><durationType>half</durationType></Rest>
</voice></Measure></Staff>
<SpannerMap>
<Ottava><eid>O_A</eid><subtype>8va</subtype><track>0</track><track2>0</track2><startTick>0/1</startTick><ticks>1/2</ticks></Ottava>
</SpannerMap>
</Score></museScore>)";

void check_pitch_roundtrip(const engrave::score::Note &note, loia::StrView label) {
    const auto &staff = *note.staff();
    const auto tick = note.chord()->tick();
    const auto pv = sem::pitch_view(note);
    const int linked = note.linked_ottava_pitch_offset();

    const auto from_concert = sem::stored_pitch(staff, tick, {pv.sounding, sem::StoredPitchDomain::CONCERT, linked, false});
    REQUIRE(from_concert, "{}: {}", label, from_concert.error().message);
    CHECK(*from_concert == pv.stored, "{} concert", label);

    const auto from_sounding = sem::stored_pitch(staff, tick, {pv.sounding, sem::StoredPitchDomain::SOUNDING, linked, false});
    REQUIRE(from_sounding, "{}: {}", label, from_sounding.error().message);
    CHECK(*from_sounding == pv.stored, "{} sounding", label);

    const auto from_written = sem::stored_pitch(staff, tick, {pv.notated, sem::StoredPitchDomain::WRITTEN, linked, false});
    REQUIRE(from_written, "{}: {}", label, from_written.error().message);
    CHECK(*from_written == pv.stored, "{} written", label);
}

} // namespace

TEST("Projection/ReadMusicMarksResolveIdenticallyThroughElementAt") {
    {
        auto doc = open_fixture(expressive_fixture);
        REQUIRE(doc, "{}", doc.error().message);
        verify_all_read_marks_resolve_via_element_at(**doc, "expressive_fixture");
    }
    {
        auto doc = open_fixture(multi_mark_order_fixture);
        REQUIRE(doc, "{}", doc.error().message);
        verify_all_read_marks_resolve_via_element_at(**doc, "multi_mark_order_fixture");
    }
    // Also verify against real score fixtures with dynamics, voices, articulations, and linked parts.
    const auto root = engrave::test::source_root();
    const loia::Array<loia::StrView, 5> fixtures{
        "engrave/tests/score/parts_data/partPropertyLinking.mscx",
        "engrave/tests/score/parts_data/voices.mscx",
        "engrave/tests/score/playback/playbackcontext_data/dynamics/dynamics_on_voices.mscx",
        "engrave/tests/score/playback/playbackcontext_data/dynamics/hairpins_and_repeats.mscx",
        "engrave/tests/io/guitarpro/data/accent.gp-ref.mscx",
    };
    loia::usize checked_real = 0;
    for (loia::StrView rel : fixtures) {
        const auto path = engrave::fs::join(root, rel);
        REQUIRE(engrave::fs::exists(path), "missing fixture {}", rel);
        const auto bytes = engrave::fs::read_file_bytes(path);
        REQUIRE(bytes, "failed reading {}", rel);
        auto doc = test::core_env().engine->open(loia::Span<const loia::u8>(bytes->data(), bytes->size()), {.format = Format::MSCX});
        REQUIRE(doc, "failed opening {}: {}", rel, doc.error().message);
        verify_all_read_marks_resolve_via_element_at(**doc, rel);
        ++checked_real;
    }
    CHECK(checked_real == fixtures.size());
}

TEST("Projection/StoredPitchInvertsPitchViewAcrossDomainsAndStaffTypes") {
    // 1. Transposing instrument (Bb clarinet: transposeChromatic = -2)
    {
        auto doc = open_fixture(clarinet_fixture);
        REQUIRE(doc, "{}", doc.error().message);
        auto &master = read_test::master_of(**doc);
        loia::usize count = 0;
        for (const auto *m = master.first_measure(); m; m = m->next_measure()) {
            for (const auto *seg = m->first(engrave::score::SegmentType::CHORD_REST); seg;
                 seg = seg->next(engrave::score::SegmentType::CHORD_REST)) {
                for (const auto *item : seg->elist()) {
                    if (!item || !item->is_chord()) continue;
                    const auto *chord = engrave::score::to_chord(item);
                    for (const auto *note : chord->notes()) {
                        const auto pv = sem::pitch_view(*note);
                        CHECK(pv.notated == pv.stored + 2); // Bb clarinet writes a major 2nd higher
                        CHECK(pv.sounding == pv.stored);
                        check_pitch_roundtrip(*note, "clarinet");
                        ++count;
                    }
                }
            }
        }
        CHECK(count > 0u);
    }

    // 2. Ottava + linked tab staff (ottava on staff 0, linked tab on staff 1)
    {
        auto doc = open_fixture(ottava_linked_tab_fixture);
        REQUIRE(doc, "{}", doc.error().message);
        auto &master = read_test::master_of(**doc);
        const auto *m = master.first_measure();
        REQUIRE(m != nullptr);
        const auto *seg = m->first(engrave::score::SegmentType::CHORD_REST);
        REQUIRE(seg != nullptr);
        const auto *std_chord = engrave::score::to_chord(seg->element(0));
        const auto *tab_chord = engrave::score::to_chord(seg->element(engrave::score::staff2track(1, 0)));
        REQUIRE((std_chord && tab_chord));
        const auto *std_note = std_chord->notes().front();
        const auto *tab_note = tab_chord->notes().front();

        const auto pv_std = sem::pitch_view(*std_note);
        CHECK(pv_std.stored == 64);
        CHECK(pv_std.notated == 64);
        CHECK(pv_std.sounding == 76); // +12 from 8va on staff 0
        check_pitch_roundtrip(*std_note, "ottava_std");

        const auto pv_tab = sem::pitch_view(*tab_note);
        CHECK(pv_tab.stored == 64);
        CHECK(pv_tab.notated == 64);
        CHECK(pv_tab.sounding == 76); // +12 from linked_ottava_pitch_offset()
        check_pitch_roundtrip(*tab_note, "ottava_linked_tab");

        // Staff-link lookup also finds the ottava offset when linked_ottava_offset == 0.
        const auto via_links =
            sem::stored_pitch(*tab_note->staff(), tab_note->chord()->tick(), {pv_tab.sounding, sem::StoredPitchDomain::CONCERT, 0, true});
        REQUIRE(via_links);
        CHECK(*via_links == pv_tab.stored);
    }

    // 3. Drum / percussion staff
    {
        auto doc = open_fixture(drum_fixture);
        REQUIRE(doc, "{}", doc.error().message);
        auto &master = read_test::master_of(**doc);
        const auto *chord = chord_at(master, {0, 1}, 0);
        REQUIRE(chord != nullptr);
        for (const auto *note : chord->notes()) {
            const auto pv = sem::pitch_view(*note);
            CHECK(pv.stored == note->pitch());
            CHECK(pv.notated == note->pitch());
            CHECK(pv.sounding == note->pitch());
            check_pitch_roundtrip(*note, "drum");
        }
    }
}

TEST("Projection/RevisionCacheHitsInvalidatesOnEditAndBypassesInSession") {
    sem::clear_projection_cache();
    sem::reset_projection_cache_stats();

    auto doc = open_fixture(expressive_fixture);
    REQUIRE(doc, "{}", doc.error().message);
    auto &master = read_test::master_of(**doc);
    const auto *measure = master.first_measure();
    REQUIRE(measure != nullptr);

    // 1. First lookup is a cache miss; second lookup at the same revision is a hit returning the same snapshot.
    const auto snap1 = sem::measure_marks(*measure);
    auto stats = sem::projection_cache_stats();
    CHECK(stats.misses == 1u);
    CHECK(stats.hits == 0u);
    CHECK(stats.bypasses == 0u);

    const auto snap2 = sem::measure_marks(*measure);
    stats = sem::projection_cache_stats();
    CHECK(stats.misses == 1u);
    CHECK(stats.hits == 1u);
    CHECK(snap1.get() == snap2.get());

    // marks_at also hits the cached per-measure snapshot.
    const auto at0 = sem::marks_at(*measure, {0, 1}, 0, 0);
    CHECK(!at0.empty());
    stats = sem::projection_cache_stats();
    CHECK(stats.hits == 2u);

    // 2. Editing the score advances source_revision and invalidates the cache.
    const auto before_count = snap1->marks.size();
    const auto edited = (*doc)->edit(make_batch(AddMarking{.type = "staff_text", .anchor = onset(0), .text = "added"}));
    REQUIRE((edited && !edited->rejection));
    const auto snap3 = sem::measure_marks(*master.first_measure());
    stats = sem::projection_cache_stats();
    CHECK(stats.invalidations >= 1u);
    CHECK(snap3->marks.size() == before_count + 1u);

    // 3. Active MutationSession bypasses cache so in-flight mutations never serve stale data.
    const auto bypasses_before = sem::projection_cache_stats().bypasses;
    auto *session = master.mutation_session();
    REQUIRE(session != nullptr);
    session->begin();
    const auto snap_in_session = sem::measure_marks(*master.first_measure());
    CHECK(sem::projection_cache_stats().bypasses == bypasses_before + 1u);
    CHECK(snap_in_session.get() != snap3.get());
    session->end(/*failed=*/false);

    // 4. Dirty normalize_state also bypasses the cache.
    const auto bypasses_before_dirty = sem::projection_cache_stats().bypasses;
    master.normalize_state.mark_full(engrave::score::normalize_dep::general);
    const auto snap_dirty = sem::measure_marks(*master.first_measure());
    CHECK(sem::projection_cache_stats().bypasses == bypasses_before_dirty + 1u);
    CHECK(snap_dirty->marks.size() == snap3->marks.size());
    engrave::score::normalize_document(master);
}
