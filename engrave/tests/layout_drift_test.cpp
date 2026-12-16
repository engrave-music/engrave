// SPDX-License-Identifier: GPL-3.0-only
#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave;
import engrave.api.internal;
import engrave.score.types;
import engrave.score.dom;
import engrave.score.editing;
import engrave.test_core;
import engrave.test_music_api;

using namespace engrave;
using namespace music_api_test;

namespace {

TEST("LayoutDrift/CanonicalPresencePreservesDuplicatesOverlapAndOrder") {
    LayoutFingerprint base, current;
    base.mmrests.push_back({2, 4, 3});
    base.mmrests.push_back({10, 12, 3});
    current.mmrests.push_back({7, 8, 2});
    current.mmrests.push_back({1, 3, 3});
    const auto beam = [](loia::u64 first, loia::u64 second) {
        return LayoutFingerprint::BeamEntry{.members = loia::Vec<ElementId>::of(ElementId{0, first}, ElementId{0, second})};
    };
    base.beams.push_back(beam(1, 2));
    base.beams.push_back(beam(4, 5));
    base.beams.push_back(beam(8, 9));
    current.beams.push_back(beam(4, 5));
    current.beams.push_back(beam(2, 3));
    current.beams.push_back(beam(4, 5));
    const auto diff = diff_layout_fingerprints(base, current);
    REQUIRE(diff.size() == 5u);
    CHECK(diff[0].at.measure_index == 7);
    CHECK(diff[1].at.measure_index == 1);
    CHECK(diff[2].at.measure_index == 10);
    CHECK(diff[3].element == (ElementId{0, 2}));
    CHECK(diff[4].element == (ElementId{0, 8}));
}

loia::u64 total_layouts(const Document &doc, const ScoreSel &sel = {}) {
    auto stats = doc.layout_stats(sel);
    CHECK(stats);
    if (!stats) return 0;
    return stats->whole_layout_count + stats->range_layout_count;
}

bool has_drift(const LayoutDrift &drift, DriftKind kind) {
    return any_of_in(drift.items, [kind](const LayoutDriftItem &item) { return item.kind == kind; });
}

void check_cold_drift(Document &doc, const LayoutDrift &warm) {
    const auto layouts = total_layouts(doc);
    const auto cold = doc.layout_drift("cold");
    REQUIRE(cold);
    CHECK(total_layouts(doc) == layouts);
    CHECK(cold->baseline_revision == warm.baseline_revision);
    CHECK(cold->current_revision == warm.current_revision);
    REQUIRE(cold->items.size() == warm.items.size());
    for (loia::usize i = 0; i < warm.items.size(); ++i) {
        const auto &a = cold->items[i];
        const auto &b = warm.items[i];
        CHECK(a.kind == b.kind);
        CHECK(a.at == b.at);
        CHECK(a.end == b.end);
        CHECK(a.element == b.element);
        CHECK(a.detail == b.detail);
    }
}

bool has_conflict(const loia::Vec<LockConflict> &conflicts, LockConflictKind kind) {
    return any_of_in(conflicts, [kind](const LockConflict &c) { return c.kind == kind; });
}

} // namespace

TEST("LayoutDrift/ColdCheckpointIsIsolatedAndRepeatable") {
    auto doc = blank_pair();
    REQUIRE(doc);
    const Document &source = **doc;
    const auto &state = DocAccess::impl(source);
    const auto *master = state.master.get();
    const auto *output = master->layout_data_store();
    const auto revision = source.revision();
    const auto ids = source.measure_ids();
    REQUIRE((ids && ids->size() == 2u));
    REQUIRE(source.outline());
    REQUIRE(source.query({}));
    REQUIRE(source.get(MeasureIndex{0}));
    REQUIRE(source.read_music({}));
    REQUIRE(source.audio_mix());
    REQUIRE(source.audio_tracks());
    REQUIRE(source.lint());
    REQUIRE(source.preview_lock_systems({.unlock = true}));
    CHECK(!source.query({.layout_boxes = true}));
    CHECK(!source.get(Address{PageAddress{}}));
    CHECK(!source.lint({.geometry = true}));
    CHECK(!source.preview_lock_systems({}));
    REQUIRE((*doc)->checkpoint("cold"));
    const auto bytes = state.checkpoints.front().snapshot.bytes;
    CHECK(state.checkpoints.front().layouts.empty());
    CHECK(total_layouts(source) == 0u);
    REQUIRE(!refused((*doc)->edit(make_batch(SetLayoutBreak{MeasureIndex{0}, "line", true}))));
    const auto edited_revision = source.revision();
    const auto source_revision = master->source_revision();
    CHECK(total_layouts(source) == 0u);

    for (int attempt = 0; attempt < 2; ++attempt) {
        auto drift = (*doc)->layout_drift("cold");
        REQUIRE(drift);
        CHECK(drift->baseline_revision == revision);
        CHECK(drift->current_revision == edited_revision);
        REQUIRE(drift->items.size() == 2u);
        for (loia::usize i = 0; i < 2; ++i) {
            const auto &item = drift->items[i];
            CHECK(item.kind == DriftKind::SYSTEM_BOUNDARY_MOVED);
            CHECK(item.at.measure == (*ids)[i]);
            REQUIRE(item.end);
            CHECK(item.end->measure == (*ids)[i]);
        }
        CHECK(total_layouts(source) == 1u);
        REQUIRE(state.master.get() == master);
        CHECK(master->source_revision() == source_revision);
        CHECK(source.revision() == edited_revision);
        CHECK(master->layout_data_store() == output);
        CHECK(state.layout_outputs.size() == 1u);
        CHECK(state.checkpoints.front().snapshot.bytes == bytes);
        CHECK(state.checkpoints.front().layouts.empty());
    }
    REQUIRE((*doc)->restore_checkpoint("cold"));
    const auto restored = (*doc)->layout_drift("cold");
    REQUIRE(restored);
    CHECK(restored->items.empty());
}

TEST("LayoutDrift/CheckpointBudgetAndFontGeneration") {
    auto doc = blank_pair();
    REQUIRE(doc);
    auto &state = DocAccess::impl(**doc);
    REQUIRE((*doc)->checkpoint("saved"));
    const auto cold_bytes = state.checkpoints.front().byte_count;
    REQUIRE((*doc)->layout());
    state.checkpoint_byte_limit = cold_bytes;
    auto rejected = (*doc)->checkpoint("saved");
    REQUIRE(!rejected);
    CHECK(rejected.error().code == ErrorCode::RESOURCE_LIMIT);
    CHECK(state.checkpoints.front().layouts.empty());
    CHECK(state.checkpoints.front().byte_count == cold_bytes);
    state.checkpoint_byte_limit += 4096;
    REQUIRE((*doc)->checkpoint("saved"));
    const auto &entry = state.checkpoints.front();
    REQUIRE(entry.layouts.size() == 1u);
    const auto &saved = entry.layouts.front();
    CHECK(entry.byte_count >= entry.snapshot.byte_count + saved.fingerprint.estimated_bytes);
    CHECK(saved.font_generation == state.engine->font_generation);

    // Simulate a font reload. Neither the old fingerprint nor its generation is rewritten.
    const auto original_generation = state.engine->font_generation;
    ++state.engine->font_generation;
    const auto drift = (*doc)->layout_drift("saved");
    state.engine->font_generation = original_generation;
    REQUIRE(drift);
    CHECK(drift->items.empty());
    CHECK(saved.font_generation == original_generation);
    CHECK(total_layouts(**doc) == 2u);
}

TEST("LayoutDrift/ExcerptAndMasterAreIndependent") {
    auto doc = blank_pair();
    REQUIRE(doc);
    const auto part = (*doc)->outline()->parts.front().id;
    REQUIRE(!refused((*doc)->edit(make_batch(GenerateExcerpts{loia::Vec<Ref>::of(Ref{part})}))));
    const ScoreSel excerpt{(*doc)->outline()->excerpts.front().id};
    REQUIRE((*doc)->layout(excerpt));
    REQUIRE((*doc)->checkpoint("part"));
    const auto &state = DocAccess::impl(**doc);
    REQUIRE(state.checkpoints.front().layouts.size() == 1u);
    CHECK(state.checkpoints.front().layouts.front().excerpt == excerpt.excerpt);
    CHECK(total_layouts(**doc) == 0u);
    CHECK(total_layouts(**doc, excerpt) == 1u);
    const auto warm = (*doc)->layout_drift("part", excerpt);
    REQUIRE(warm);
    CHECK(warm->items.empty());
    const auto cold = (*doc)->layout_drift("part");
    REQUIRE(cold);
    CHECK(cold->items.empty());
    CHECK(total_layouts(**doc) == 1u);
    CHECK(total_layouts(**doc, excerpt) == 1u);

    REQUIRE(!refused((*doc)->edit(make_batch(single(0, 60)))));
    REQUIRE((*doc)->checkpoint("dirty"));
    CHECK(state.checkpoints.back().layouts.empty());
    CHECK(total_layouts(**doc, excerpt) == 1u);
    const auto dirty = (*doc)->layout_drift("dirty", excerpt);
    REQUIRE(dirty);
    CHECK(dirty->items.empty());
    CHECK(total_layouts(**doc, excerpt) == 2u);
    CHECK(total_layouts(**doc) == 1u);
}

TEST("LayoutDrift/AllSevenDriftKindsAndZeroLayoutOnEdit") {
    using namespace engrave::score;

    // 1. SYSTEM_BOUNDARY_MOVED & PAGE_BOUNDARY_MOVED + zero-layout-on-edit + geometry reuse + rebase
    {
        auto doc = open_fixture(piano_score_xml(R"(
<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>whole</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord></voice></Measure>
<Measure><voice><Chord><durationType>whole</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord></voice></Measure>
<Measure><voice><Chord><durationType>whole</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord></voice></Measure>
<Measure><voice><Chord><durationType>whole</durationType><Note><pitch>65</pitch><tpc>13</tpc></Note></Chord></voice></Measure>)"));
        REQUIRE(doc);

        auto missing = (*doc)->layout_drift("nonexistent");
        REQUIRE(!missing);
        CHECK(missing.error().code == ErrorCode::NOT_FOUND);
        CHECK(total_layouts(**doc) == 0u);

        REQUIRE((*doc)->layout());
        const auto after_baseline = total_layouts(**doc);
        const auto revision = (*doc)->revision();
        REQUIRE((*doc)->checkpoint("before"));
        CHECK(total_layouts(**doc) == after_baseline);
        REQUIRE(DocAccess::impl(**doc).checkpoints.front().layouts.size() == 1u);

        auto clean = (*doc)->layout_drift("before");
        REQUIRE(clean);
        CHECK(clean->items.empty());
        CHECK(total_layouts(**doc) == after_baseline);

        // Source edits must NOT run layout.
        auto edit1 = (*doc)->edit(make_batch(SetLayoutBreak{MeasureIndex{1}, "line", true}));
        REQUIRE(!refused(edit1));
        CHECK(total_layouts(**doc) == after_baseline);

        auto drift1 = (*doc)->layout_drift("before");
        REQUIRE(drift1);
        CHECK(drift1->baseline_revision == revision);
        CHECK(drift1->current_revision == (*doc)->revision());
        CHECK(has_drift(*drift1, DriftKind::SYSTEM_BOUNDARY_MOVED));
        const auto after_drift1 = total_layouts(**doc);
        CHECK(after_drift1 == after_baseline + 1u);

        // A second comparison reuses current geometry.
        auto cached = (*doc)->layout_drift("before");
        REQUIRE(cached);
        CHECK(cached->items.size() == drift1->items.size());
        CHECK(total_layouts(**doc) == after_drift1);

        // Only an explicit replacement advances the baseline.
        REQUIRE((*doc)->checkpoint("before"));
        CHECK(total_layouts(**doc) == after_drift1);
        auto after_rebase = (*doc)->layout_drift("before");
        REQUIRE(after_rebase);
        CHECK(after_rebase->baseline_revision == (*doc)->revision());
        CHECK(after_rebase->items.empty());

        // Trigger PAGE_BOUNDARY_MOVED without running layout during edit.
        const auto before_page_edit = total_layouts(**doc);
        auto edit2 = (*doc)->edit(make_batch(SetLayoutBreak{MeasureIndex{1}, "page", true}));
        REQUIRE(!refused(edit2));
        CHECK(total_layouts(**doc) == before_page_edit);

        auto drift2 = (*doc)->layout_drift("before");
        REQUIRE(drift2);
        CHECK(has_drift(*drift2, DriftKind::PAGE_BOUNDARY_MOVED));
    }

    // 2. SPANNER_SPAN_SHIFTED (both same segment count endpoint shift and segment count split)
    {
        auto doc = open_fixture(piano_score_xml(R"(
<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><durationType>quarter</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>
<Chord><durationType>half</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord></voice></Measure>
<Measure><voice><Chord><durationType>whole</durationType><Note><pitch>65</pitch><tpc>13</tpc></Note></Chord></voice></Measure>)"));
        REQUIRE(doc);
        auto &master = read_test::master_of(**doc);
        auto add_hp = (*doc)->edit(make_batch(AddSpanner{"HairPin", onset(0, 0), onset(2, 0), {}}));
        REQUIRE(!refused(add_hp));
        REQUIRE(!master.spanner_list().empty());

        REQUIRE((*doc)->checkpoint("cold"));
        REQUIRE((*doc)->layout());
        REQUIRE((*doc)->checkpoint("before"));
        const auto layouts_before = total_layouts(**doc);

        // Shift the hairpin's musical span while keeping segment count == 1 (insert a measure before bar 0).
        auto shifted = (*doc)->edit(make_batch(InsertMeasures{.before = MeasureIndex{0}, .count = 1}));
        REQUIRE(!refused(shifted));
        CHECK(total_layouts(**doc) == layouts_before);

        auto drift = (*doc)->layout_drift("before");
        REQUIRE(drift);
        check_cold_drift(**doc, *drift);
        CHECK(has_drift(*drift, DriftKind::SPANNER_SPAN_SHIFTED));

        // Now add a hairpin across bars 1..2 (to bar 2's end) and split it across systems with a line break.
        auto added = (*doc)->edit(make_batch(AddSpannerToBarEnd{"HairPin", onset(0, 1), MeasureEnd{MeasureIndex{2}}, {}}));
        REQUIRE(!refused(added));
        REQUIRE((*doc)->checkpoint("cold"));
        REQUIRE((*doc)->layout());
        REQUIRE((*doc)->checkpoint("before"));
        const auto before_split = total_layouts(**doc);
        auto split = (*doc)->edit(make_batch(SetLayoutBreak{MeasureIndex{1}, "line", true}));
        REQUIRE(!refused(split));
        CHECK(total_layouts(**doc) == before_split);
        auto split_drift = (*doc)->layout_drift("before");
        REQUIRE(split_drift);
        check_cold_drift(**doc, *split_drift);
        CHECK(has_drift(*split_drift, DriftKind::SPANNER_SPAN_SHIFTED));
    }

    // 3. BEAM_SPAN_SHIFTED & DIRECTION_FLIPPED (stem, slur, tuplet)
    {
        auto doc = open_fixture(piano_score_xml(R"(
<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>eighth</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>
<Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Tuplet><normalNotes>2</normalNotes><actualNotes>3</actualNotes><baseNote>eighth</baseNote></Tuplet>
<Chord><durationType>eighth</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>
<Chord><durationType>eighth</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>
<endTuplet/>
<Rest><durationType>quarter</durationType></Rest></voice></Measure>)"));
        REQUIRE(doc);
        auto &master = read_test::master_of(**doc);
        auto *m0 = master.first_measure();
        auto *seg0 = m0->first(SegmentType::CHORD_REST);
        auto *seg1 = seg0->next(SegmentType::CHORD_REST);
        auto *seg2 = seg1->next(SegmentType::CHORD_REST);
        auto *c1 = to_chord(seg1->element(0));
        auto *c2 = to_chord(seg2->element(0));
        REQUIRE((c1 && c2));

        // Add a slur on c1..c2 so we can test slur direction flip too.
        auto slur_res = (*doc)->edit(make_batch(AddSpanner{"Slur", from_engine(c1->eid()), from_engine(c2->eid()), {}}));
        REQUIRE(!refused(slur_res));
        REQUIRE(!master.spanner_list().empty());
        const auto slur_id = from_engine(master.spanner_list().front()->eid());

        REQUIRE((*doc)->checkpoint("cold"));
        REQUIRE((*doc)->layout());
        REQUIRE((*doc)->checkpoint("before"));
        const auto layouts_before = total_layouts(**doc);

        // Break the beam on c1 and flip c2's stem direction (C4 -> C6) and slur direction.
        auto edited = (*doc)->edit(make_batch(SetProperty{from_engine(c1->eid()), "BeamMode", engrave::Enum{"no"}},
                                              SetPitch{.note = from_engine(c2->notes().front()->eid()), .pitch = 84},
                                              SetProperty{slur_id, "up", engrave::Enum{"down"}}));
        REQUIRE(!refused(edited));
        CHECK(total_layouts(**doc) == layouts_before);

        auto drift = (*doc)->layout_drift("before");
        REQUIRE(drift);
        check_cold_drift(**doc, *drift);
        CHECK(has_drift(*drift, DriftKind::BEAM_SPAN_SHIFTED));
        CHECK(has_drift(*drift, DriftKind::DIRECTION_FLIPPED));
    }

    // 4. OVERRIDE_DORMANT (spanner segment 1 override becomes dormant when spanner collapses to 1 system)
    {
        auto doc = open_fixture(piano_score_xml(R"(
<Measure><LayoutBreak><subtype>line</subtype></LayoutBreak><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>whole</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord></voice></Measure>
<Measure><voice>
<Chord><durationType>half</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>
<Chord><durationType>half</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord></voice></Measure>)"));
        REQUIRE(doc);
        auto &master = read_test::master_of(**doc);
        auto add_hp = (*doc)->edit(make_batch(AddSpanner{"HairPin", onset(0, 0), onset(2, 1), {}}));
        REQUIRE(!refused(add_hp));
        REQUIRE(!master.spanner_list().empty());
        auto *hp = master.spanner_list().front();
        const auto hp_id = from_engine(hp->eid());

        // Author an override on spanner_segment ordinal 1 (which is active while split across 2 systems).
        AuthoredTargetRef seg1_target{.owner = hp_id, .role = "spanner_segment", .ordinal = 1};
        auto set_ov = (*doc)->edit(make_batch(SetProperty{seg1_target, "color", engrave::Color{200, 10, 10, 255}}));
        REQUIRE(!refused(set_ov));

        REQUIRE((*doc)->checkpoint("cold"));
        REQUIRE((*doc)->layout());
        REQUIRE((*doc)->checkpoint("before"));
        REQUIRE(hp->nsegments() == 2u);
        const auto layouts_before = total_layouts(**doc);

        // Remove the line break -> hairpin collapses to 1 segment -> ordinal 1 override becomes dormant.
        auto collapse = (*doc)->edit(make_batch(SetLayoutBreak{MeasureIndex{0}, "line", false}));
        REQUIRE(!refused(collapse));
        CHECK(total_layouts(**doc) == layouts_before);

        auto drift = (*doc)->layout_drift("before");
        REQUIRE(drift);
        check_cold_drift(**doc, *drift);
        CHECK(hp->nsegments() == 1u);
        CHECK(has_drift(*drift, DriftKind::OVERRIDE_DORMANT));
    }

    // 5. MMREST_REGROUPED
    {
        auto doc = open_fixture(R"(<museScore version="5.00"><Score><Division>480</Division>
<Style><createMultiMeasureRests>1</createMultiMeasureRests></Style>
<Part id="1"><Staff/><trackName>Piano</trackName><Instrument id="piano"/></Part>
<Staff id="1">
<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig><Rest><durationType>measure</durationType><duration>1/1</duration></Rest></voice></Measure>
<Measure><voice><Rest><durationType>measure</durationType><duration>1/1</duration></Rest></voice></Measure>
<Measure><voice><Rest><durationType>measure</durationType><duration>1/1</duration></Rest></voice></Measure>
<Measure><voice><Rest><durationType>measure</durationType><duration>1/1</duration></Rest></voice></Measure>
</Staff></Score></museScore>)");
        REQUIRE(doc);
        REQUIRE((*doc)->checkpoint("cold"));
        REQUIRE((*doc)->layout());
        REQUIRE((*doc)->checkpoint("before"));
        const auto layouts_before = total_layouts(**doc);

        auto enter = (*doc)->edit(make_batch(single(0, 60, 1)));
        REQUIRE(!refused(enter));
        CHECK(total_layouts(**doc) == layouts_before);

        auto drift = (*doc)->layout_drift("before");
        REQUIRE(drift);
        check_cold_drift(**doc, *drift);
        CHECK(has_drift(*drift, DriftKind::MMREST_REGROUPED));
    }
}

TEST("LayoutDrift/LockSystemsConflictPreviewAndSectionBreakPreservation") {
    using namespace engrave::score;

    auto doc = open_fixture(R"(<museScore version="5.00"><Score><Division>480</Division>
<Style><createMultiMeasureRests>1</createMultiMeasureRests></Style>
<Part id="1"><Staff/><trackName>Piano</trackName><Instrument id="piano"/></Part>
<Staff id="1">
<Measure><LayoutBreak><eid>S_1</eid><subtype>section</subtype><pause>4.5</pause>
<startWithLongNames>1</startWithLongNames><startWithMeasureOne>1</startWithMeasureOne>
<firstSystemIndentation>1</firstSystemIndentation></LayoutBreak>
<voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>whole</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord></voice></Measure>
<Measure><LayoutBreak><subtype>page</subtype></LayoutBreak>
<voice><Chord><durationType>whole</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord></voice></Measure>
<Measure><LayoutBreak><subtype>line</subtype></LayoutBreak>
<voice><Chord><durationType>whole</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord></voice></Measure>
<Measure><LayoutBreak><subtype>nobreak</subtype></LayoutBreak>
<voice><Chord><durationType>whole</durationType><Note><pitch>65</pitch><tpc>13</tpc></Note></Chord></voice></Measure>
<Measure><voice><Rest><durationType>measure</durationType><duration>1/1</duration></Rest></voice></Measure>
<Measure><voice><Rest><durationType>measure</durationType><duration>1/1</duration></Rest></voice></Measure>
</Staff></Score></museScore>)");
    REQUIRE(doc);
    auto &master = read_test::master_of(**doc);

    // Generate an excerpt so the section break has linked-part links.
    const auto outline = (*doc)->outline();
    REQUIRE(outline);
    auto gen = (*doc)->edit(make_batch(GenerateExcerpts{loia::Vec<Ref>::of(outline->parts.front().id)}));
    REQUIRE(!refused(gen));
    REQUIRE(master.excerpts().size() == 1u);

    auto *m0 = master.first_measure();
    auto *m1 = m0->next_measure();
    auto *m2 = m1->next_measure();
    auto *m3 = m2->next_measure();
    auto *orig_section = m0->section_break_element();
    REQUIRE(orig_section != nullptr);
    const auto orig_eid = orig_section->eid();
    REQUIRE(orig_section->link_list().size() >= 2u);
    auto *excerpt = master.excerpts().front()->excerpt_score();
    auto *copy = excerpt->first_measure()->section_break_element();
    REQUIRE(copy);
    const auto copy_eid = copy->eid();
    copy->set_pause(2.25);
    const auto check_sections = [&](Document &document) {
        auto &score = read_test::master_of(document);
        REQUIRE(score.excerpts().size() == 1u);
        auto *part = score.excerpts().front()->excerpt_score();
        for (auto *s : loia::Array{static_cast<Score *>(&score), part}) {
            CHECK(!s->first_measure()->section_break());
            auto *section = harness::measure_at(s, 3)->section_break_element();
            REQUIRE(section);
            CHECK(section->eid() == (s == part ? copy_eid : orig_eid));
            CHECK_NEAR(section->pause(), s == part ? 2.25 : 4.5, 1e-9);
            CHECK(section->start_with_long_names());
            CHECK(section->start_with_measure_one());
            CHECK(section->first_system_indentation());
            CHECK(section->link_list().size() == 2u);
        }
    };
    CHECK(total_layouts(**doc) == 0u);

    // Preview explicit lock covering bars 0..3 -> must detect SECTION_BREAK_MOVED, PAGE_BREAK_MOVED, LINE_BREAK_REMOVED, NO_BREAK_REMOVED with 0 layouts.
    LockSystems lock_op;
    lock_op.mode = LockSystems::Mode::EXPLICIT;
    lock_op.groups.push_back({MeasureIndex{0}, MeasureIndex{3}});
    auto preview = (*doc)->preview_lock_systems(lock_op);
    REQUIRE(preview);
    CHECK(total_layouts(**doc) == 0u);
    CHECK(has_conflict(*preview, LockConflictKind::SECTION_BREAK_MOVED));
    CHECK(has_conflict(*preview, LockConflictKind::PAGE_BREAK_MOVED));
    CHECK(has_conflict(*preview, LockConflictKind::LINE_BREAK_REMOVED));
    CHECK(has_conflict(*preview, LockConflictKind::NO_BREAK_REMOVED));

    // Also preview MMREST_SPLIT on bars 4..5 by locking only bar 4.
    LockSystems mmr_split_op;
    mmr_split_op.mode = LockSystems::Mode::EXPLICIT;
    mmr_split_op.groups.push_back({MeasureIndex{4}, MeasureIndex{4}});
    auto mmr_preview = (*doc)->preview_lock_systems(mmr_split_op);
    REQUIRE(mmr_preview);
    CHECK(has_conflict(*mmr_preview, LockConflictKind::MMREST_SPLIT));
    CHECK(total_layouts(**doc) == 0u);

    // Execute LockSystems with accept_conflicts = false -> must reject with Reason::LOCK_CONFLICT and not mutate score.
    const auto rev_before = (*doc)->revision();
    auto rejected = (*doc)->edit(make_batch(lock_op), EditOptions{});
    REQUIRE(rejected);
    REQUIRE(rejected->rejection);
    CHECK(rejected->rejection->error.code == ErrorCode::EDIT_REJECTED);
    CHECK(rejected->rejection->error.reason == Reason::LOCK_CONFLICT);
    CHECK(!rejected->rejection->error.lock_conflicts.empty());
    CHECK((*doc)->revision() == rev_before);
    CHECK(m0->section_break_element() == orig_section);
    CHECK(total_layouts(**doc) == 0u);

    // Execute LockSystems with accept_conflicts = true (still 0 layouts in EXPLICIT mode!).
    lock_op.accept_conflicts = true;
    auto accepted = (*doc)->edit(make_batch(lock_op), EditOptions{});
    REQUIRE(!refused(accepted));
    CHECK(total_layouts(**doc) == 0u);

    // Verify section break moved to m3, preserving ALL properties, persisted EID, excerpt links, AND coexisting with PAGE break!
    check_sections(**doc);
    CHECK(m3->section_break_element() == orig_section);
    CHECK(harness::measure_at(excerpt, 3)->section_break_element() == copy);
    CHECK(m3->page_break());
    CHECK(!m2->line_break());
    CHECK(!m3->no_break());
    REQUIRE(master.system_locks()->all_locks().size() == 1u);

    // Preview overlapping lock -> detects EXISTING_LOCK_OVERLAP.
    LockSystems overlap_op;
    overlap_op.mode = LockSystems::Mode::EXPLICIT;
    overlap_op.groups.push_back({MeasureIndex{1}, MeasureIndex{2}});
    auto overlap_preview = (*doc)->preview_lock_systems(overlap_op);
    REQUIRE(overlap_preview);
    CHECK(has_conflict(*overlap_preview, LockConflictKind::EXISTING_LOCK_OVERLAP));

    // Unlock stays 100% layout-free and preserves the section break properties, EID, and excerpt links.
    LockSystems unlock_op;
    unlock_op.unlock = true;
    auto unlocked = (*doc)->edit(make_batch(unlock_op), EditOptions{});
    REQUIRE(!refused(unlocked));
    CHECK(total_layouts(**doc) == 0u);
    CHECK(master.system_locks()->all_locks().empty());
    check_sections(**doc);
    auto reopened = reload(**doc);
    REQUIRE(reopened);
    check_sections(**reopened);
    auto &saved = read_test::master_of(**reopened);
    auto *saved_part = saved.excerpts().front()->excerpt_score();
    auto *independent = harness::measure_at(saved_part, 3)->section_break_element();
    independent->set_appearance_linked_to_master(false);
    lock_op.groups.front().last = MeasureIndex{5};
    REQUIRE(!refused((*reopened)->edit(make_batch(lock_op))));
    CHECK(saved.last_measure()->section_break());
    CHECK(harness::measure_at(saved_part, 3)->section_break_element() == independent);
    CHECK(!saved_part->last_measure()->section_break());

    // Mode::CURRENT_LAYOUT is an explicit geometry op that locks the laid-out systems.
    LockSystems current_op;
    current_op.mode = LockSystems::Mode::CURRENT_LAYOUT;
    current_op.accept_conflicts = true;
    auto locked_current = (*doc)->edit(make_batch(current_op), EditOptions{});
    REQUIRE(!refused(locked_current));
    CHECK(total_layouts(**doc) > 0u);
    CHECK(!master.system_locks()->all_locks().empty());
}

TEST("LayoutDrift/ExplicitSystemLockWithMultiMeasureRestsUsesSourceRanges") {
    auto doc = open_fixture(piano_score_xml(R"(
<Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>
<Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>)"));
    REQUIRE(doc);
    REQUIRE(!refused((*doc)->edit(make_batch(SetStyle{{}, "createMultiMeasureRests", true}))));
    auto &score = read_test::master_of(**doc);
    REQUIRE(score.style().style_b(score::Sid::CREATE_MULTI_MEASURE_RESTS));
    const score::RangeLock page(score.first_measure(), score.last_measure());
    score.add_page_lock(page);
    LockSystems op{.mode = LockSystems::Mode::EXPLICIT};
    op.groups.push_back({MeasureIndex{0}, MeasureIndex{1}});
    auto preview = (*doc)->preview_lock_systems(op);
    REQUIRE((preview && preview->empty()));
    REQUIRE(!refused((*doc)->edit(make_batch(op))));
    CHECK(score.system_locks()->all_locks() == loia::Vec<score::RangeLock>::of(page));
    CHECK(score.page_locks()->all_locks() == loia::Vec<score::RangeLock>::of(page));
    CHECK(total_layouts(**doc) == 0u);
}

TEST("LayoutDrift/PageLockChangesRequireAcceptance") {
    auto doc = open_fixture(piano_score_xml(R"(
<Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>
<Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>
<Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>
<Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>)"));
    REQUIRE(doc);
    auto &score = read_test::master_of(**doc);
    auto bars = harness::measures_of(&score);
    REQUIRE(bars.size() == 4u);
    score.add_page_lock({bars[0], bars[1]});
    score.add_page_lock({bars[2], bars[3]});
    const auto before = score.page_locks()->all_locks();
    const auto revision = (*doc)->revision();
    LockSystems op{.mode = LockSystems::Mode::EXPLICIT};
    op.groups.push_back({MeasureIndex{1}, MeasureIndex{2}});
    auto preview = (*doc)->preview_lock_systems(op);
    REQUIRE(preview);
    CHECK(count_if_in(*preview, [](const auto &c) { return c.kind == LockConflictKind::EXISTING_LOCK_OVERLAP; }) == 2u);
    auto rejected = (*doc)->edit(make_batch(op));
    REQUIRE((rejected && rejected->rejection));
    CHECK(rejected->rejection->error.reason == Reason::LOCK_CONFLICT);
    CHECK((*doc)->revision() == revision);
    CHECK(score.page_locks()->all_locks() == before);
    CHECK(score.system_locks()->all_locks().empty());
    op.accept_conflicts = true;
    REQUIRE(!refused((*doc)->edit(make_batch(op))));
    const auto after = score.page_locks()->all_locks();
    REQUIRE(after.size() == 2u);
    CHECK(after[0] == score::RangeLock(bars[0], bars[2]));
    CHECK(after[1] == score::RangeLock(bars[3], bars[3]));
    op.groups.front().last = MeasureIndex{3};
    auto merged = (*doc)->preview_lock_systems(op);
    REQUIRE(merged);
    CHECK(any_of_in(*merged, [](const auto &c) { return c.at.measure_index == 3 && c.kind == LockConflictKind::EXISTING_LOCK_OVERLAP; }));
    REQUIRE(!refused((*doc)->edit(make_batch(op))));
    CHECK(score.page_locks()->all_locks() == loia::Vec<score::RangeLock>::of(score::RangeLock(bars[0], bars[3])));
    CHECK(total_layouts(**doc) == 0u);
}

TEST("LayoutDrift/GeometryLintRules") {
    // 1. ONE_BAR_SYSTEM + DYNAMIC_HAIRPIN_COLLISION
    auto doc = open_fixture(piano_score_xml(R"(
<Measure><LayoutBreak><subtype>line</subtype></LayoutBreak><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Dynamic><eid>D_1</eid><subtype>fff</subtype><autoplace>0</autoplace><offset x="2.0" y="0.0"/></Dynamic>
<Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
<Chord><durationType>quarter</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>
<Chord><durationType>quarter</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>
<Chord><durationType>quarter</durationType><Note><pitch>65</pitch><tpc>13</tpc></Note></Chord></voice></Measure>
<Measure><voice><Chord><durationType>whole</durationType><Note><pitch>67</pitch><tpc>15</tpc></Note></Chord></voice></Measure>
<Measure><voice><Chord><durationType>whole</durationType><Note><pitch>69</pitch><tpc>17</tpc></Note></Chord></voice></Measure>)"));
    REQUIRE(doc);
    auto add_hp = (*doc)->edit(make_batch(AddSpanner{"HairPin", onset(0, 0), onset(3, 0), make_props(Prop{"autoplace", false})}));
    REQUIRE(!refused(add_hp));
    CHECK(total_layouts(**doc) == 0u);

    // With geometry = false: ZERO layout, both geometry rules skipped.
    const Document &source = **doc;
    auto source_only = source.lint({.geometry = false});
    REQUIRE(source_only);
    CHECK(total_layouts(**doc) == 0u);
    CHECK(any_of_in(source_only->skipped_rules, [](auto r) { return r == LintRule::ONE_BAR_SYSTEM; }));
    CHECK(any_of_in(source_only->skipped_rules, [](auto r) { return r == LintRule::DYNAMIC_HAIRPIN_COLLISION; }));
    CHECK(none_of_in(source_only->findings,
                     [](const auto &f) { return f.rule == LintRule::ONE_BAR_SYSTEM || f.rule == LintRule::DYNAMIC_HAIRPIN_COLLISION; }));

    // With geometry = true: runs layout, skipped_rules empty, reports both findings.
    auto with_geom = (*doc)->lint({.geometry = true});
    REQUIRE(with_geom);
    CHECK(total_layouts(**doc) > 0u);
    CHECK(with_geom->skipped_rules.empty());
    CHECK(any_of_in(with_geom->findings,
                    [](const auto &f) { return f.rule == LintRule::ONE_BAR_SYSTEM && f.at.measure_index == 0 && !f.elements.empty(); }));
    CHECK(any_of_in(with_geom->findings, [](const auto &f) {
        return f.rule == LintRule::DYNAMIC_HAIRPIN_COLLISION && f.at.measure_index == 0 && f.elements.size() == 2u;
    }));

    // A 1-measure score must NOT trigger ONE_BAR_SYSTEM.
    auto single_bar = open_fixture(piano_score_xml(R"(
<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Chord><durationType>whole</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord></voice></Measure>)"));
    REQUIRE(single_bar);
    auto single_report = (*single_bar)->lint({.geometry = true});
    REQUIRE(single_report);
    CHECK(single_report->skipped_rules.empty());
    CHECK(none_of_in(single_report->findings, [](const auto &f) { return f.rule == LintRule::ONE_BAR_SYSTEM; }));
}
