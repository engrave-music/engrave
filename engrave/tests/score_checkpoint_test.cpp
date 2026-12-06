/* SPDX-License-Identifier: GPL-3.0-only */

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

#include <gtest/gtest.h>
#include <loia/box.h>
#include <loia/optional.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "engrave/src/api/handles.h"
#include "engrave/src/api/state.h"
#include "engrave/src/score/score_semantic.h"
#include "engrave/tests/core_test_env.h"
#include "engrave/tests/harness/harness.h"
#include "engraving/automation/automationdata.h"
#include "engraving/automation/automationtypes.h"
#include "engraving/dom/accidental.h"
#include "engraving/dom/beam.h"
#include "engraving/dom/chord.h"
#include "engraving/dom/clef.h"
#include "engraving/dom/domid.h"
#include "engraving/dom/excerpt.h"
#include "engraving/dom/factory.h"
#include "engraving/dom/hairpin.h"
#include "engraving/dom/harmony.h"
#include "engraving/dom/image.h"
#include "engraving/dom/imageStore.h"
#include "engraving/dom/instrchange.h"
#include "engraving/dom/instrument.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/note.h"
#include "engraving/dom/page.h"
#include "engraving/dom/part.h"
#include "engraving/dom/realizedharmony.h"
#include "engraving/dom/rest.h"
#include "engraving/dom/score.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/sig.h"
#include "engraving/dom/slur.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/stafftext.h"
#include "engraving/dom/stafftype.h"
#include "engraving/dom/stafftypechange.h"
#include "engraving/dom/tempotimeline.h"
#include "engraving/dom/tie.h"
#include "engraving/dom/tiejumppointlist.h"
#include "engraving/dom/tuplet.h"
#include "engraving/editing/mutationsession.h"
#include "engraving/infrastructure/dompoolstore.h"
#include "engraving/infrastructure/eidregister.h"
#include "engraving/infrastructure/linkgrouppool.h"
#include "engraving/infrastructure/scorecheckpoint.h"
#include "engraving/infrastructure/typeddompool.h"
#include "engraving/rendering/score/layoutdatastore.h"
#include "engraving/style/style.h"
#include "read_test_fixture.h"

using namespace mu::engraving;
using namespace read_test;

namespace {

struct SnapshotPoolPayload {
    int *rollback_clear_count = nullptr;
    int *child_delete_count = nullptr;
    bool has_dom_child = false;
    loia::String label;
    loia::Vec<int> values;

    SnapshotPoolPayload(int *clear_cnt, int *child_cnt, loia::StrView text, loia::Vec<int> vals)
        : rollback_clear_count(clear_cnt), child_delete_count(child_cnt), has_dom_child(true), label(text), values(loia::move(vals)) {}

    SnapshotPoolPayload(const SnapshotPoolPayload &other) = default;

    ~SnapshotPoolPayload() noexcept {
        if (has_dom_child && child_delete_count) {
            ++(*child_delete_count);
        }
    }

    void clear_dom_links_for_rollback() noexcept {
        has_dom_child = false;
        if (rollback_clear_count) {
            ++(*rollback_clear_count);
        }
    }
};

std::string export_mscx_bytes(engrave::Document &doc) {
    auto exported = doc.export_score({.format = engrave::Format::MSCX});
    EXPECT_TRUE(exported) << (exported ? "" : exported.error().message.c_str());
    if (!exported) return {};
    return std::string(reinterpret_cast<const char *>(exported->data()), exported->size());
}

loia::String fixture_path(loia::StrView rel) { return engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, rel); }

} // namespace

TEST(ScoreCheckpointTest, PoolSnapshotCasesABCDCommitDropAndMultiChunk) {
    int clear_calls = 0;
    int child_deletes = 0;

    TypedDomPool<SnapshotPoolPayload, 8> pool(ElementType::NOTE);

    // Populate 20 items across 3 chunks (0..7, 8..15, 16..19).
    loia::Vec<DomId> initial_ids;
    for (int i = 0; i < 20; ++i) {
        loia::Vec<int> vals;
        vals.push_back(i);
        vals.push_back(i * 10);
        auto [id, ptr] = pool.emplace(&clear_calls, &child_deletes, loia::format("item_{}", i), loia::move(vals));
        ASSERT_NE(ptr, nullptr);
        initial_ids.push_back(id);
    }

    // Create holes (Case A dead-in-both candidates & slots to be reused for Case B).
    for (size_t idx : {1u, 5u, 9u, 14u}) {
        auto *ptr = pool.get(initial_ids[idx]);
        ASSERT_NE(ptr, nullptr);
        pool.destroy(ptr, initial_ids[idx].index());
    }
    EXPECT_EQ(pool.live_count(), 16u);
    EXPECT_EQ(pool.chunk_count(), 3u);
    EXPECT_EQ(child_deletes, 4);

    // Commit-drop test: capture and immediately destroy snapshot without restoring.
    {
        auto commit_snap = pool.capture_snapshot();
        EXPECT_EQ(commit_snap.live_count, 16u);
    }
    EXPECT_EQ(clear_calls, 16);
    EXPECT_EQ(child_deletes, 4);
    EXPECT_EQ(pool.live_count(), 16u);

    // Capture rollback snapshot.
    clear_calls = 0;
    auto snap = pool.capture_snapshot();

    // Case C: mutate surviving slots in place.
    for (size_t idx : {0u, 8u, 16u}) {
        auto *ptr = pool.get(initial_ids[idx]);
        ASSERT_NE(ptr, nullptr);
        ptr->label = "mutated";
        ptr->values.push_back(999);
    }

    // Case D: destroy slots that were live in snapshot (bumping their generations).
    for (size_t idx : {2u, 10u, 18u}) {
        auto *ptr = pool.get(initial_ids[idx]);
        ASSERT_NE(ptr, nullptr);
        pool.destroy(ptr, initial_ids[idx].index());
    }

    // Case B: allocate new slots filling holes AND adding 2 extra chunks (chunks 3 & 4).
    loia::Vec<DomId> created_ids;
    for (int i = 0; i < 20; ++i) {
        loia::Vec<int> vals;
        vals.push_back(1000 + i);
        auto [id, ptr] = pool.emplace(&clear_calls, &child_deletes, loia::format("new_{}", i), loia::move(vals));
        ASSERT_NE(ptr, nullptr);
        created_ids.push_back(id);
    }
    EXPECT_GE(pool.chunk_count(), 5u);

    const int child_deletes_before_restore = child_deletes;
    pool.restore_snapshot(loia::move(snap));

    // Zero child_deletes during rollback teardown; every destroyed/snapshot payload used clear_dom_links_for_rollback.
    EXPECT_EQ(child_deletes, child_deletes_before_restore);
    EXPECT_EQ(pool.chunk_count(), 3u);
    EXPECT_EQ(pool.live_count(), 16u);

    // Verify Case A holes remain dead and Case C/D slots match exact original DomId, generation, and payload.
    for (size_t i = 0; i < initial_ids.size(); ++i) {
        const bool expected_dead = (i == 1 || i == 5 || i == 9 || i == 14);
        auto *ptr = pool.get(initial_ids[i]);
        if (expected_dead) {
            EXPECT_EQ(ptr, nullptr) << "slot " << i;
        } else {
            ASSERT_NE(ptr, nullptr) << "slot " << i;
            EXPECT_EQ(ptr->label, loia::format("item_{}", i));
            ASSERT_EQ(ptr->values.size(), 2u);
            EXPECT_EQ(ptr->values[0], static_cast<int>(i));
            EXPECT_EQ(ptr->values[1], static_cast<int>(i * 10));
        }
    }

    // Subsequent allocations & full teardown must succeed cleanly under ASan.
    loia::Vec<DomId> post_ids;
    for (int i = 0; i < 12; ++i) {
        auto [id, ptr] = pool.emplace(&clear_calls, &child_deletes, "post", loia::Vec<int>{});
        ASSERT_NE(ptr, nullptr);
        post_ids.push_back(id);
    }
    loia::Vec<DomId> all_live;
    pool.for_each_live([&](DomId id, SnapshotPoolPayload &) { all_live.push_back(id); });
    for (DomId id : all_live) {
        pool.destroy(pool.get(id), id.index());
    }
    EXPECT_TRUE(pool.empty());
}

TEST(ScoreCheckpointTest, CompositeDomRollbackCommitDropAndSubsequentEdit) {
    auto doc = open_path(fixture_path("engrave/tests/data/write470/spanners.mscx"));
    ASSERT_TRUE(doc.has_value());
    MasterScore &master = master_of(**doc);
    master.ensure_layout();
    ASSERT_TRUE(master.sanity_check().has_value());

    const std::string baseline_mscx = export_mscx_bytes(**doc);
    const uint64_t baseline_live = master.dom_pool()->total_live();
    const size_t baseline_eids = master.eid_register()->size();
    const uint32_t baseline_links = master.link_pool()->live_group_count();
    const size_t baseline_measures = master.nmeasures();

    Measure *first_m = master.first_measure();
    ASSERT_NE(first_m, nullptr);
    const DomId first_measure_id = first_m->dom_id();

    // Find an existing chord & note to verify exact DomId/gen preservation across mutation and deletion.
    Note *target_note = nullptr;
    Chord *target_chord = nullptr;
    for (Segment *s = first_m->first(SegmentType::CHORD_REST); s && !target_note; s = s->next(SegmentType::CHORD_REST)) {
        if (EngravingItem *el = s->element(0); el && el->is_chord()) {
            target_chord = to_chord(el);
            if (!target_chord->notes().empty()) {
                target_note = target_chord->notes().front();
            }
        }
    }
    ASSERT_NE(target_chord, nullptr);
    ASSERT_NE(target_note, nullptr);
    const DomId chord_id = target_chord->dom_id();
    const DomId note_id = target_note->dom_id();
    const int orig_pitch = target_note->pitch();

    // 1. Commit-drop path: capture & drop without rolling back.
    {
        ScoreCheckpoint dropped = ScoreCheckpoint::capture(master);
        EXPECT_TRUE(static_cast<bool>(dropped));
    }
    master.ensure_layout();
    ASSERT_TRUE(master.sanity_check().has_value());
    EXPECT_EQ(master.dom_pool()->total_live(), baseline_live);
    EXPECT_EQ(export_mscx_bytes(**doc), baseline_mscx);

    // 2. Rollback path: heavy composite mutations inside a MutationSession.
    ScoreCheckpoint cp = ScoreCheckpoint::capture(master);

    master.mutation_session()->begin();
    // Modify note pitch, add accidental/barline/measure/MStaff, and delete a measure.
    target_note->set_pitch(orig_pitch + 5);
    target_note->set_tpc_from_pitch();
    master.append_measures(2);
    mutate_add_mstaff(first_m, 0);
    mutate_remove_mstaff(first_m, 0);
    if (Measure *last_m = master.last_measure(); last_m && last_m != first_m) {
        master.remove_measures(last_m, last_m);
    }
    // Add a Tuplet on the first chord.
    if (Segment *seg = target_chord->segment()) {
        Tuplet *tup = Factory::create_tuplet(first_m);
        tup->set_track(0);
        tup->set_ratio(Fraction(3, 2));
        tup->set_ticks(target_chord->ticks());
        tup->set_tick(seg->tick());
        tup->add(target_chord);
    }
    EXPECT_NE(master.dom_pool()->total_live(), baseline_live);

    // Roll back while MutationSession is still active (simulating failed transaction).
    loia::move(cp).rollback(master);
    master.mutation_session()->end(true);

    // Verify exact pool, EID, LinkGroup, DomId, layout, sanity, and byte-identical MSCX invariants.
    EXPECT_EQ(master.dom_pool()->total_live(), baseline_live);
    EXPECT_EQ(master.eid_register()->size(), baseline_eids);
    EXPECT_EQ(master.link_pool()->live_group_count(), baseline_links);
    EXPECT_EQ(master.nmeasures(), baseline_measures);

    EXPECT_EQ(master.dom_pool()->get_object(first_measure_id), first_m);
    auto *restored_chord = master.dom_pool()->get_concrete<Chord>(chord_id);
    auto *restored_note = master.dom_pool()->get_concrete<Note>(note_id);
    ASSERT_NE(restored_chord, nullptr);
    ASSERT_NE(restored_note, nullptr);
    EXPECT_EQ(restored_note->pitch(), orig_pitch);
    EXPECT_EQ(restored_chord->tuplet(), nullptr);

    master.ensure_layout();
    ASSERT_TRUE(master.sanity_check().has_value());
    EXPECT_EQ(export_mscx_bytes(**doc), baseline_mscx);

    // 3. Subsequent committed edit after rollback must work cleanly.
    {
        Command cmd(master);
        restored_note->change_property(Pid::PITCH, orig_pitch + 2);
        cmd.commit();
    }
    master.ensure_layout();
    ASSERT_TRUE(master.sanity_check().has_value());
    EXPECT_EQ(restored_note->pitch(), orig_pitch + 2);
    EXPECT_NE(export_mscx_bytes(**doc), baseline_mscx);
}

TEST(ScoreCheckpointTest, NonTrivialSubObjectsRebindAndCommitDrop) {
    auto doc = open_path(fixture_path("engrave/tests/data/write470/ties.mscx"));
    ASSERT_TRUE(doc.has_value());
    MasterScore &master = master_of(**doc);
    master.ensure_layout();
    ASSERT_TRUE(master.sanity_check().has_value());

    Measure *m1 = master.first_measure();
    ASSERT_NE(m1, nullptr);
    Segment *seg1 = m1->first(SegmentType::CHORD_REST);
    ASSERT_NE(seg1, nullptr);
    Part *part = master.parts().front();
    Staff *staff = master.staff(0);
    ASSERT_NE(part, nullptr);
    ASSERT_NE(staff, nullptr);

    // Find a tied note pair in ties.mscx.
    Note *tied_start = nullptr;
    Note *tied_end = nullptr;
    Tie *existing_tie = nullptr;
    for (Measure *m = master.first_measure(); m && !existing_tie; m = m->next_measure()) {
        for (Segment *s = m->first(SegmentType::CHORD_REST); s && !existing_tie; s = s->next(SegmentType::CHORD_REST)) {
            if (EngravingItem *el = s->element(0); el && el->is_chord()) {
                for (Note *n : to_chord(el)->notes()) {
                    if (n->tie_for() && n->tie_for()->end_note()) {
                        tied_start = n;
                        existing_tie = n->tie_for();
                        tied_end = existing_tie->end_note();
                        break;
                    }
                }
            }
        }
    }
    ASSERT_NE(existing_tie, nullptr);
    ASSERT_NE(tied_start, nullptr);
    ASSERT_NE(tied_end, nullptr);

    // Set up ALL non-trivial sub-objects on baseline score inside a committed transaction:
    // 1) InstrumentChange registered in Part::instruments_ + MidiMapping
    // 2) Non-owning StaffTypeChange pointing into Staff::staff_type_list_
    // 3) Harmony with RealizedHarmony
    // 4) Note::jump_points_ + Tie::jump_point_
    // 5) Image with ImageStoreItem reference
    InstrumentChange *ic = nullptr;
    StaffTypeChange *stc = nullptr;
    Harmony *harm = nullptr;
    Image *img = nullptr;
    ImageStoreItem *img_store_item = nullptr;
    {
        Command cmd(master);

        ic = Factory::create_instrument_change(seg1);
        ic->set_track(0);
        Instrument alt_instr(*part->instrument());
        alt_instr.set_track_name("Oboe");
        ic->set_instrument(alt_instr);
        seg1->add(ic);
        master.rebuild_midi_mapping();

        stc = Factory::create_staff_type_change(m1);
        stc->set_track(0);
        StaffType custom_st = *staff->staff_type(m1->tick());
        custom_st.set_lines(6);
        StaffType *stored_st = staff->set_staff_type(m1->tick(), custom_st);
        stc->set_staff_type(stored_st, false);
        m1->add(stc);

        harm = Factory::create_harmony(seg1);
        harm->set_track(0);
        harm->set_harmony("Cmaj7");
        seg1->add(harm);
        EXPECT_FALSE(harm->get_realized_harmony().notes().empty());

        constexpr loia::StrView minimal_svg = "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"10\" height=\"10\"></svg>";
        img = Factory::create_image(m1);
        img->set_track(0);
        ASSERT_TRUE(img->load_from_data(
            "svg", loia::Span<const loia::u8>(reinterpret_cast<const loia::u8 *>(minimal_svg.data()), minimal_svg.size())));
        img_store_item = img->store_item();
        ASSERT_NE(img_store_item, nullptr);
        ASSERT_TRUE(img_store_item->is_used());
        m1->add(img);

        cmd.commit();
    }

    auto *jp = new TieJumpPoint(tied_end, true, 0, true);
    tied_start->tie_jump_points()->add(jp);
    existing_tie->set_jump_point(jp);
    ASSERT_EQ(tied_start->tie_jump_points()->find_jump_point("jumpPoint0"), jp);
    ASSERT_EQ(existing_tie->jump_point(), jp);

    const DomId ic_id = ic->dom_id();
    const DomId stc_id = stc->dom_id();
    const DomId harm_id = harm->dom_id();
    const DomId img_id = img->dom_id();
    const DomId tie_id = existing_tie->dom_id();
    const DomId start_note_id = tied_start->dom_id();
    const size_t baseline_midi_size = master.midi_mapping().size();
    const uint64_t baseline_live = master.dom_pool()->total_live();

    // Commit-drop test: must leave ImageStoreItem referenced and all sub-objects intact.
    {
        ScoreCheckpoint dropped = ScoreCheckpoint::capture(master);
        EXPECT_TRUE(static_cast<bool>(dropped));
    }
    EXPECT_TRUE(img_store_item->is_used());
    EXPECT_EQ(harm->realized_harmony().harmony(), harm);
    EXPECT_EQ(stc->staff_type(), staff->staff_type(m1->tick()));
    ASSERT_NE(tied_start->tie_jump_points()->find_jump_point("jumpPoint0"), nullptr);
    EXPECT_EQ(existing_tie->jump_point(), tied_start->tie_jump_points()->find_jump_point("jumpPoint0"));

    // Capture checkpoint, then heavily mutate & destroy every non-trivial sub-object.
    ScoreCheckpoint cp = ScoreCheckpoint::capture(master);
    {
        master.mutation_session()->begin();

        // Mutate primary instrument & remove InstrumentChange + rebuild MIDI mapping.
        part->instrument()->set_track_name("MutatedPrimary");
        seg1->remove(ic);
        delete ic;
        master.rebuild_midi_mapping();

        // Mutate StaffTypeChange + Staff::staff_type_list_.
        StaffType mutated_st = *staff->staff_type(m1->tick());
        mutated_st.set_lines(3);
        staff->set_staff_type(m1->tick(), mutated_st);
        m1->remove(stc);
        delete stc;

        // Mutate and delete Harmony.
        harm->set_harmony("F#m7");
        seg1->remove(harm);
        delete harm;

        // Clear TieJumpPointList (nulls Tie::jump_point_).
        tied_start->tie_jump_points()->clear();
        EXPECT_EQ(existing_tie->jump_point(), nullptr);

        // Delete existing Image (drops ImageStoreItem refcount to 0) and create a new Image.
        m1->remove(img);
        delete img;
        EXPECT_FALSE(img_store_item->is_used());

        constexpr loia::StrView extra_svg = "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"20\" height=\"20\"></svg>";
        Image *extra_img = Factory::create_image(m1);
        extra_img->set_track(0);
        ASSERT_TRUE(extra_img->load_from_data(
            "svg", loia::Span<const loia::u8>(reinterpret_cast<const loia::u8 *>(extra_svg.data()), extra_svg.size())));
        m1->add(extra_img);
    }

    // Roll back!
    loia::move(cp).rollback(master);
    master.mutation_session()->end(true);

    EXPECT_EQ(master.dom_pool()->total_live(), baseline_live);

    // 1) Verify Part + InstrumentChange + MidiMapping rebinds.
    auto *r_ic = master.dom_pool()->get_concrete<InstrumentChange>(ic_id);
    ASSERT_NE(r_ic, nullptr);
    ASSERT_NE(r_ic->instrument(), nullptr);
    EXPECT_EQ(r_ic->instrument()->track_name(), "Oboe");
    EXPECT_EQ(part->instrument(seg1->tick()), r_ic->instrument());
    EXPECT_NE(part->instrument()->track_name(), "MutatedPrimary");
    EXPECT_EQ(master.midi_mapping().size(), baseline_midi_size);

    // 2) Verify Staff + StaffTypeChange rebind.
    auto *r_stc = master.dom_pool()->get_concrete<StaffTypeChange>(stc_id);
    ASSERT_NE(r_stc, nullptr);
    EXPECT_FALSE(r_stc->owns_staff_type());
    EXPECT_EQ(r_stc->staff_type(), staff->staff_type(m1->tick()));
    EXPECT_EQ(r_stc->staff_type()->lines(), 6);

    // 3) Verify Harmony + RealizedHarmony rebind.
    auto *r_harm = master.dom_pool()->get_concrete<Harmony>(harm_id);
    ASSERT_NE(r_harm, nullptr);
    EXPECT_EQ(r_harm->realized_harmony().harmony(), r_harm);
    EXPECT_EQ(r_harm->harmony_name(), "Cmaj7");
    EXPECT_FALSE(r_harm->get_realized_harmony().notes().empty());

    // 4) Verify Note::jump_points_ <-> Tie::jump_point_ rebind.
    auto *r_note = master.dom_pool()->get_concrete<Note>(start_note_id);
    auto *r_tie = master.dom_pool()->get_concrete<Tie>(tie_id);
    ASSERT_NE(r_note, nullptr);
    ASSERT_NE(r_tie, nullptr);
    TieJumpPoint *r_jp = r_note->tie_jump_points()->find_jump_point("jumpPoint0");
    ASSERT_NE(r_jp, nullptr);
    EXPECT_EQ(r_tie->jump_point(), r_jp);
    EXPECT_EQ(r_jp->jump_point_list(), r_note->tie_jump_points());
    EXPECT_EQ(r_jp->jump_point_list()->note(), r_note);
    EXPECT_TRUE(r_jp->active());

    // 5) Verify Image + ImageStoreItem refcount restored.
    auto *r_img = master.dom_pool()->get_concrete<Image>(img_id);
    ASSERT_NE(r_img, nullptr);
    EXPECT_EQ(r_img->store_item(), img_store_item);
    EXPECT_TRUE(img_store_item->is_used());

    master.ensure_layout();
    ASSERT_TRUE(master.sanity_check().has_value());
}

TEST(ScoreCheckpointTest, ExcerptAddRemoveAndAddThenRemoveRollback) {
    auto doc = open_path(fixture_path("engrave/tests/data/write470/excerpts.mscx"));
    ASSERT_TRUE(doc.has_value());
    MasterScore &master = master_of(**doc);
    master.ensure_layout();
    ASSERT_FALSE(master.excerpts().empty());
    for (Excerpt *ex : master.excerpts()) {
        ASSERT_NE(ex, nullptr);
        ASSERT_NE(ex->excerpt_score(), nullptr);
        ex->excerpt_score()->ensure_layout();
    }
    ASSERT_TRUE(master.sanity_check().has_value());

    const size_t baseline_excerpt_count = master.excerpts().size();
    Excerpt *orig_ex0 = master.excerpts()[0];
    Score *orig_ex0_score = orig_ex0->excerpt_score();
    const loia::String orig_ex0_name = orig_ex0->name();
    const uint64_t baseline_live = master.dom_pool()->total_live();
    const uint32_t baseline_links = master.link_pool()->live_group_count();
    const size_t baseline_eids = master.eid_register()->size();
    const std::string baseline_mscx = export_mscx_bytes(**doc);

    // Subcase A: Roll back ADDING a new excerpt (with its own LayoutDataStore!).
    {
        ScoreCheckpoint cp = ScoreCheckpoint::capture(master);
        master.mutation_session()->begin();
        auto *added = new Excerpt(&master);
        added->set_name("TempRollbackPart");
        added->append_part(master.parts().front());
        master.init_and_add_excerpt(added, false);
        ASSERT_EQ(master.excerpts().size(), baseline_excerpt_count + 1);
        added->excerpt_score()->ensure_layout();

        loia::move(cp).rollback(master);
        master.mutation_session()->end(true);
    }

    EXPECT_EQ(master.excerpts().size(), baseline_excerpt_count);
    EXPECT_EQ(master.excerpts()[0], orig_ex0);
    EXPECT_EQ(master.excerpts()[0]->excerpt_score(), orig_ex0_score);
    EXPECT_EQ(master.dom_pool()->total_live(), baseline_live);
    EXPECT_EQ(master.link_pool()->live_group_count(), baseline_links);
    EXPECT_EQ(master.eid_register()->size(), baseline_eids);
    master.ensure_layout();
    orig_ex0_score->ensure_layout();
    ASSERT_TRUE(master.sanity_check().has_value());
    EXPECT_EQ(export_mscx_bytes(**doc), baseline_mscx);

    // Subcase B: Roll back REMOVING an existing excerpt (verifying exact Excerpt* & Score* address preservation).
    {
        ScoreCheckpoint cp = ScoreCheckpoint::capture(master);
        master.mutation_session()->begin();
        orig_ex0->set_name("MutatedBeforeRemove");
        mutate_excerpt_membership(orig_ex0, false);
        EXPECT_EQ(master.excerpts().size(), baseline_excerpt_count - 1);

        loia::move(cp).rollback(master);
        master.mutation_session()->end(true);
    }

    ASSERT_EQ(master.excerpts().size(), baseline_excerpt_count);
    EXPECT_EQ(master.excerpts()[0], orig_ex0);
    EXPECT_EQ(master.excerpts()[0]->excerpt_score(), orig_ex0_score);
    EXPECT_EQ(master.excerpts()[0]->name(), orig_ex0_name);
    EXPECT_EQ(master.dom_pool()->total_live(), baseline_live);
    EXPECT_EQ(master.link_pool()->live_group_count(), baseline_links);
    EXPECT_EQ(master.eid_register()->size(), baseline_eids);
    master.ensure_layout();
    orig_ex0_score->ensure_layout();
    ASSERT_TRUE(master.sanity_check().has_value());
    EXPECT_EQ(export_mscx_bytes(**doc), baseline_mscx);

    // Subcase C: Add AND remove a brand-new excerpt in the same tx (sits in detached_roots), then roll back (0 leaks under ASan!).
    {
        ScoreCheckpoint cp = ScoreCheckpoint::capture(master);
        master.mutation_session()->begin();
        auto *ephemeral = new Excerpt(&master);
        ephemeral->set_name("EphemeralPart");
        ephemeral->append_part(master.parts().front());
        master.init_and_add_excerpt(ephemeral, false);
        mutate_excerpt_membership(ephemeral, false);

        loia::move(cp).rollback(master);
        master.mutation_session()->end(true);
    }

    ASSERT_EQ(master.excerpts().size(), baseline_excerpt_count);
    EXPECT_EQ(master.dom_pool()->total_live(), baseline_live);
    EXPECT_EQ(master.link_pool()->live_group_count(), baseline_links);
    master.ensure_layout();
    ASSERT_TRUE(master.sanity_check().has_value());
}

TEST(ScoreCheckpointTest, LargeMetaTagsCowCaptureMutationAndRollback) {
    auto doc = open_path(fixture_path("engrave/tests/data/write470/minimal.mscx"));
    ASSERT_TRUE(doc.has_value());
    MasterScore &master = master_of(**doc);

    constexpr size_t payload_bytes = 14u * 1024u * 1024u;
    master.meta_tags()["large metadata"] = loia::String::repeated('A', payload_bytes);
    const char *const orig_data_ptr = static_cast<const Score &>(master).meta_tags().at("large metadata").data();

    // Commit-drop: O(1) capture shares buffer without copying 14 MiB.
    {
        ScoreCheckpoint dropped = ScoreCheckpoint::capture(master);
        const auto &const_tags = static_cast<const Score &>(master).meta_tags();
        EXPECT_EQ(const_tags.at("large metadata").data(), orig_data_ptr);
    }
    EXPECT_EQ(static_cast<const Score &>(master).meta_tags().at("large metadata").data(), orig_data_ptr);

    // Capture, mutate (triggers COW detach), then roll back (restores original shared buffer).
    ScoreCheckpoint cp = ScoreCheckpoint::capture(master);
    EXPECT_EQ(static_cast<const Score &>(master).meta_tags().at("large metadata").data(), orig_data_ptr);

    master.meta_tags()["large metadata"] = "short_replacement";
    EXPECT_EQ(static_cast<const Score &>(master).meta_tags().at("large metadata"), "short_replacement");
    EXPECT_NE(static_cast<const Score &>(master).meta_tags().at("large metadata").data(), orig_data_ptr);

    loia::move(cp).rollback(master);
    const loia::String &restored = static_cast<const Score &>(master).meta_tags().at("large metadata");
    EXPECT_EQ(restored.size(), payload_bytes);
    EXPECT_EQ(restored.data(), orig_data_ptr);
    EXPECT_EQ(restored[0], 'A');
    EXPECT_EQ(restored[payload_bytes - 1], 'A');
}

TEST(ScoreCheckpointTest, AutomationDataCowMutationAndRollback) {
    auto doc = open_path(fixture_path("tests/data/inputs/golden/hairpins_and_repeats.mscx"));
    ASSERT_TRUE(doc.has_value());
    MasterScore &master = master_of(**doc);
    master.ensure_layout();

    // Trigger automation initialization via update_repeat_list / init_automation.
    master.init_automation();
    auto baseline_data = master.automation_data();
    ASSERT_TRUE(baseline_data.has_value());
    const AutomationData *const baseline_ptr = baseline_data->get();
    const AutomationCurveMap baseline_curves = baseline_ptr->curves();
    const BeatsPerSecond baseline_mult = master.runtime_tempo_state().multiplier;
    const double baseline_tempo_0 = master.tempo(Fraction(0, 1)).val;

    // Release our local Arc reference so master holds the sole ref before checkpoint capture.
    baseline_data.reset();

    ScoreCheckpoint cp = ScoreCheckpoint::capture(master);
    {
        auto shared_after_capture = master.automation_data();
        ASSERT_TRUE(shared_after_capture.has_value());
        EXPECT_EQ(shared_after_capture->get(), baseline_ptr);
    }

    // Mutate tempo curve, tempo multiplier, and tempo timeline override.
    AutomationPointEdits edits;
    AutomationPoint custom_pt;
    custom_pt.value.in_value = AutomationPoint::ExplicitArrival{0.75};
    custom_pt.value.out_value = 0.75;
    custom_pt.generated = false;
    edits.push_back(AutomationPointEdit{0, AutomationPointEdit::SetPoint{custom_pt}});
    master.apply_automation_points(tempo_key, edits);
    master.set_tempo_multiplier(BeatsPerSecond(1.5));

    // COW must have detached automation_data_ from baseline_ptr!
    {
        auto mutated_data = master.automation_data();
        ASSERT_TRUE(mutated_data.has_value());
        EXPECT_NE(mutated_data->get(), baseline_ptr);
        EXPECT_DOUBLE_EQ(master.runtime_tempo_state().multiplier.val, 1.5);
    }

    loia::move(cp).rollback(master);

    auto restored_data = master.automation_data();
    ASSERT_TRUE(restored_data.has_value());
    EXPECT_EQ(restored_data->get(), baseline_ptr);
    EXPECT_EQ(restored_data->get()->curves().size(), baseline_curves.size());
    EXPECT_DOUBLE_EQ(master.runtime_tempo_state().multiplier.val, baseline_mult.val);
    EXPECT_DOUBLE_EQ(master.tempo(Fraction(0, 1)).val, baseline_tempo_0);
    EXPECT_EQ(master.tempo_timeline_override(), nullptr);
}

namespace {

template <typename... Ops>
engrave::Batch make_batch(Ops &&...ops) {
    return engrave::Batch{loia::Vec<engrave::Op>::of(engrave::Op{loia::forward<Ops>(ops)}...)};
}

template <typename... P>
loia::Vec<engrave::Pitch> make_pitches(P... pitches) {
    return loia::Vec<engrave::Pitch>::of(engrave::Pitch{pitches, loia::nullopt}...);
}

engrave::Op runtime_fail_op(loia::usize op_index = 0) {
    // OpRef item 99 passes preflight (op_index < current_op) and fails at runtime after earlier ops mutate the DOM.
    return engrave::SetProperty{engrave::OpRef{op_index, 99}, "color", engrave::Color{0, 0, 0}};
}

std::string native_source_bytes(engrave::Document &doc) {
    auto exported = music::export_native_score(engrave::DocumentAccess::context(doc), engrave::DocumentAccess::project(doc), "mscx",
                                               music::ExportOptions{.standalone_score = true, .transaction_snapshot = true});
    EXPECT_TRUE(exported) << (exported ? "" : exported.error().message.c_str());
    return exported ? std::string(exported->data(), exported->size()) : std::string{};
}

loia::String golden_path(std::string_view name) {
    const loia::StrView wanted(name.data(), name.size());
    for (const auto &path : engrave::test::core_env().golden_corpus) {
        if (engrave::fs::filename(path) == wanted) return path;
    }
    return {};
}

loia::Optional<loia::Box<engrave::Document>> open_golden(std::string_view name) {
    const loia::String path = golden_path(name);
    EXPECT_FALSE(path.empty()) << "missing golden fixture: " << name;
    if (path.empty()) return loia::nullopt;
    auto opened = engrave::test::core_env().engine->open(path);
    EXPECT_TRUE(opened) << name << ": " << (opened ? "" : opened.error().message.c_str());
    return opened ? loia::Optional<loia::Box<engrave::Document>>(loia::move(*opened)) : loia::nullopt;
}

struct OracleState {
    std::string native_mscx;
    std::vector<std::string> score_mscx;
    std::vector<std::string> live_ids;
    std::vector<std::string> eid_entries;
    size_t eid_size = 0;
    uint32_t link_groups = 0;
    uint64_t pool_live = 0;
    std::vector<std::string> midi_mapping;
    std::vector<std::string> sigmap;
    loia::Optional<AutomationCurveMap> automation;
    std::string tempo_summary;
    std::vector<std::string> styles;
    std::vector<std::string> excerpts;
    loia::u64 revision = 0;
    uint64_t source_revision = 0;
    uint64_t saved_revision = 0;
    size_t layout_store_count = 0;
};

OracleState capture_oracle(engrave::Document &doc) {
    OracleState st;
    MasterScore &master = master_of(doc);
    st.native_mscx = native_source_bytes(doc);

    auto push_public_mscx = [&](engrave::ScoreSel sel) {
        auto bytes = doc.export_score({.format = engrave::Format::MSCX, .score = sel});
        EXPECT_TRUE(bytes) << (bytes ? "" : bytes.error().message.c_str());
        if (bytes) {
            st.score_mscx.emplace_back(reinterpret_cast<const char *>(bytes->data()), bytes->size());
        }
    };
    push_public_mscx({});
    for (Excerpt *ex : master.excerpts()) {
        if (ex && ex->excerpt_score() && ex->excerpt_score()->eid().is_valid()) {
            push_public_mscx({engrave::from_engine(ex->excerpt_score()->eid())});
        }
    }

    for (const auto &entry : engrave::live_ids(master)) {
        st.live_ids.push_back(
            engrave::harness::to_std(loia::format("{} {} {}/{}/{}", engrave::to_string(entry.id), entry.object->type_name(),
                                                  entry.placement.score, entry.placement.tick, entry.placement.track)));
    }
    std::ranges::sort(st.live_ids);

    st.eid_size = master.eid_register()->size();
    for (const auto &[eid, obj] : master.eid_register()->entries()) {
        st.eid_entries.push_back(engrave::harness::to_std(loia::format("{} {}", eid.to_string(), obj ? obj->type_name() : "null")));
    }
    std::ranges::sort(st.eid_entries);

    st.link_groups = master.link_pool()->live_group_count();
    st.pool_live = master.dom_pool()->total_live();

    const auto &parts = master.parts();
    for (const MidiMapping &mm : master.midi_mapping()) {
        const auto it = std::ranges::find(parts, mm.part());
        const auto part_idx = it == parts.end() ? -1 : static_cast<int>(it - parts.begin());
        st.midi_mapping.push_back(engrave::harness::to_std(
            loia::format("part={} port={} ch={} art={}", part_idx, int(mm.port()), int(mm.channel()), mm.articulation() != nullptr)));
    }

    if (const TimeSigMap *sm = master.sigmap()) {
        for (const auto &[tick, event] : *sm) {
            st.sigmap.push_back(
                engrave::harness::to_std(loia::format("{}={}/{}({}/{})", tick, event.timesig().numerator(), event.timesig().denominator(),
                                                      event.nominal().numerator(), event.nominal().denominator())));
        }
    }

    if (auto auto_data = master.automation_data(); auto_data.has_value()) {
        st.automation = (*auto_data)->curves();
    }

    const auto rt = master.runtime_tempo_state();
    const TempoTimeline &tl = master.tempo_timeline();
    st.tempo_summary = engrave::harness::to_std(loia::format(
        "mult={:.8f} t0={:.8f} u0={:.8f} u480={:.8f} u960={:.8f} u1920={:.8f} ov={}", rt.multiplier.val, master.tempo(Fraction(0, 1)).val,
        tl.utick2utime(0), tl.utick2utime(480), tl.utick2utime(960), tl.utick2utime(1920), master.tempo_timeline_override() != nullptr));

    for (const Score *sc : master.score_list()) {
        const MStyle &s = sc->style();
        st.styles.push_back(engrave::harness::to_std(
            loia::format("sp={:.6f} cp={} font={} sd={:.4f} pw={:.4f} mn={} ver={}/{}", s.spatium(), s.style_b(Sid::CONCERT_PITCH),
                         s.style_st(Sid::MUSICAL_SYMBOL_FONT), s.style_s(Sid::STAFF_DISTANCE).val(), s.style_d(Sid::PAGE_WIDTH),
                         s.style_b(Sid::SHOW_MEASURE_NUMBER), sc->mscore_version(), sc->mscore_revision())));
    }

    for (Excerpt *ex : master.excerpts()) {
        if (!ex) {
            st.excerpts.emplace_back("null");
            continue;
        }
        std::string row = engrave::harness::to_std(loia::format("name={} parts={} staves={}", ex->name(), ex->parts().size(),
                                                                ex->excerpt_score() ? ex->excerpt_score()->nstaves() : 0));
        for (const auto &[src, dst] : ex->tracks_mapping()) {
            row += engrave::harness::to_std(loia::format(" {}->{}", src, dst));
        }
        st.excerpts.push_back(std::move(row));
    }

    st.revision = doc.revision();
    st.source_revision = master.source_revision();
    st.saved_revision = master.saved_revision();
    st.layout_store_count = engrave::DocumentAccess::impl(doc).layout_outputs.size();
    return st;
}

void expect_oracle_equal(const OracleState &before, const OracleState &after, std::string_view label) {
    EXPECT_EQ(after.revision, before.revision) << label;
    EXPECT_EQ(after.source_revision, before.source_revision) << label;
    EXPECT_EQ(after.saved_revision, before.saved_revision) << label;
    EXPECT_EQ(after.pool_live, before.pool_live) << label;
    EXPECT_EQ(after.eid_size, before.eid_size) << label;
    EXPECT_EQ(after.eid_entries, before.eid_entries) << label;
    EXPECT_EQ(after.live_ids, before.live_ids) << label;
    EXPECT_EQ(after.link_groups, before.link_groups) << label;
    EXPECT_EQ(after.midi_mapping, before.midi_mapping) << label;
    EXPECT_EQ(after.sigmap, before.sigmap) << label;
    EXPECT_EQ(after.automation, before.automation) << label;
    EXPECT_EQ(after.tempo_summary, before.tempo_summary) << label;
    EXPECT_EQ(after.styles, before.styles) << label;
    EXPECT_EQ(after.excerpts, before.excerpts) << label;
    EXPECT_EQ(after.layout_store_count, before.layout_store_count) << label;
    EXPECT_EQ(after.native_mscx, before.native_mscx) << label;
    EXPECT_EQ(after.score_mscx, before.score_mscx) << label;
}

void verify_atomic_rollback(engrave::Document &doc, engrave::Batch batch, std::string_view label, bool post_commit_reopen = false,
                            bool append_fail_op = true) {
    SCOPED_TRACE(std::string(label));
    MasterScore &master = master_of(doc);
    for (Score *sc : master.score_list()) sc->ensure_layout();
    ASSERT_TRUE(master.sanity_check().has_value()) << label;

    const OracleState before = capture_oracle(doc);
    if (append_fail_op) {
        batch.ops.push_back(runtime_fail_op(0));
    }
    const loia::usize expected_fail_idx = batch.ops.size() - 1;

    const auto res = doc.edit(batch, engrave::EditOptions{.expected_revision = before.revision});
    ASSERT_TRUE(res) << label << ": " << res.error().message.c_str();
    ASSERT_TRUE(res->rejection) << label << ": expected rollback rejection";
    EXPECT_EQ(res->rejection->op_index, expected_fail_idx) << label;
    EXPECT_FALSE(res->rejection->error.poisoned) << label;
    EXPECT_EQ(res->applied, 0u) << label;
    EXPECT_EQ(res->revision, before.revision) << label;
    EXPECT_TRUE(res->created.empty()) << label;
    EXPECT_TRUE(res->removed.empty()) << label;
    EXPECT_TRUE(res->replaced.empty()) << label;

    const OracleState after = capture_oracle(doc);
    expect_oracle_equal(before, after, label);

    for (Score *sc : master.score_list()) sc->ensure_layout();
    ASSERT_TRUE(master.sanity_check().has_value()) << label;
    EXPECT_EQ(native_source_bytes(doc), before.native_mscx) << label;

    if (post_commit_reopen) {
        const auto committed = doc.edit(make_batch(engrave::InsertMeasures{loia::nullopt, 1}), engrave::EditOptions{});
        ASSERT_TRUE(committed) << label << " post-rollback commit: " << committed.error().message.c_str();
        ASSERT_FALSE(committed->rejection) << label << " post-rollback commit rejected: " << committed->rejection->error.message.c_str();
        EXPECT_EQ(doc.revision(), before.revision + 1) << label;
        for (Score *sc : master.score_list()) sc->ensure_layout();
        ASSERT_TRUE(master.sanity_check().has_value()) << label;

        const auto saved = doc.export_score({.format = engrave::Format::MSCZ});
        ASSERT_TRUE(saved) << label << " MSCZ export: " << saved.error().message.c_str();
        auto reopened = engrave::test::core_env().engine->open(saved->as_span());
        ASSERT_TRUE(reopened) << label << " MSCZ reopen: " << reopened.error().message.c_str();
        for (Score *sc : master_of(**reopened).score_list()) sc->ensure_layout();
        ASSERT_TRUE(master_of(**reopened).sanity_check().has_value()) << label;
    }
}

engrave::ElementId first_measure_id(engrave::Document &doc, int index = 0) {
    Measure *m = master_of(doc).first_measure();
    for (int i = 0; i < index && m; ++i) m = m->next_measure();
    EXPECT_NE(m, nullptr);
    return m ? engrave::from_engine(m->eid()) : engrave::ElementId{};
}

std::pair<engrave::ElementId, engrave::ElementId> find_neighbour_crs(engrave::Document &doc) {
    MasterScore &master = master_of(doc);
    std::vector<ChordRest *> crs;
    for (Measure *m = master.first_measure(); m; m = m->next_measure()) {
        for (Segment *s = m->first(SegmentType::CHORD_REST); s; s = s->next(SegmentType::CHORD_REST)) {
            if (EngravingItem *el = s->element(0); el && el->is_chord_rest() && el->eid().is_valid()) {
                crs.push_back(to_chord_rest(el));
            }
        }
    }
    for (size_t i = 1; i < crs.size(); ++i) {
        if (crs[i - 1]->tick() + crs[i - 1]->ticks() == crs[i]->tick()) {
            return {engrave::from_engine(crs[i - 1]->eid()), engrave::from_engine(crs[i]->eid())};
        }
    }
    return {};
}

engrave::ElementId find_tiable_note_id(engrave::Document &doc) {
    MasterScore &master = master_of(doc);
    for (Measure *m = master.first_measure(); m; m = m->next_measure()) {
        for (Segment *s = m->first(SegmentType::CHORD_REST); s; s = s->next(SegmentType::CHORD_REST)) {
            if (EngravingItem *el = s->element(0); el && el->is_chord()) {
                for (Note *n : to_chord(el)->notes()) {
                    Note *end = search_tie_note(n);
                    if (!n->tie_for() && !n->tie_back() && end && !end->tie_back() && n->eid().is_valid()) {
                        return engrave::from_engine(n->eid());
                    }
                }
            }
        }
    }
    return {};
}

} // namespace

TEST(ScoreCheckpointTest, ExhaustiveAll28ApiOpsAtomicRollbackOracle) {
    using Prop = loia::Pair<loia::String, engrave::Value>;
    using Props = loia::Vec<Prop>;
    std::set<std::string> covered_ops;

    auto cover = [&](std::string op_name, engrave::Document &doc, engrave::Batch batch, bool post_commit = false) {
        covered_ops.insert(op_name);
        verify_atomic_rollback(doc, loia::move(batch), op_name, post_commit);
    };

    // --- MeasureOps (7) ---
    {
        auto doc = open_golden("linked_parts.mscx");
        ASSERT_TRUE(doc);
        cover("InsertMeasures", **doc, make_batch(engrave::InsertMeasures{first_measure_id(**doc, 0), 2}));
        cover("InsertMeasures(VBox)", **doc, make_batch(engrave::InsertMeasures{loia::nullopt, 1, "VBox"}));
        cover("RemoveMeasures", **doc, make_batch(engrave::RemoveMeasures{first_measure_id(**doc, 1), first_measure_id(**doc, 1)}), true);
    }
    {
        auto doc = open_golden("hairpins_and_repeats.mscx");
        ASSERT_TRUE(doc);
        cover("SetTimeSig", **doc, make_batch(engrave::SetTimeSig{first_measure_id(**doc, 1), {3, 4}}), true);
    }
    {
        auto doc = open_golden("linked_parts.mscx");
        ASSERT_TRUE(doc);
        cover("SetKeySig", **doc, make_batch(engrave::SetKeySig{first_measure_id(**doc, 0), 3, loia::nullopt}));
    }
    {
        auto doc = open_golden("custom_part_name.mscx");
        ASSERT_TRUE(doc);
        cover("InsertClef", **doc, make_batch(engrave::InsertClef{engrave::RelativePosition{engrave::MeasureIndex{1}, 0, 0, {0, 1}}, "F"}));
        cover("SetRepeatBarlines", **doc, make_batch(engrave::SetRepeatBarlines{first_measure_id(**doc, 1), true, true, 3}), true);
    }
    {
        auto doc = open_golden("repeat_with_2_voltas.mscx");
        ASSERT_TRUE(doc);
        cover("SetLayoutBreak", **doc, make_batch(engrave::SetLayoutBreak{first_measure_id(**doc, 1), "section", true}));
    }

    // --- NoteOps (6) ---
    {
        auto doc = open_golden("chordline_path.mscx");
        ASSERT_TRUE(doc);
        const auto chord_id = engrave::harness::find_id(**doc, "Chord");
        cover("EnterNotes", **doc,
              make_batch(engrave::EnterNotes{engrave::RelativePosition{engrave::MeasureIndex{0}, 0, 0, {3, 4}}, {1, 2}, make_pitches(65)}));
        cover("AddGraceChord", **doc,
              make_batch(engrave::AddGraceChord{chord_id, engrave::GraceEntry{engrave::GraceKind::Appoggiatura, {1, 8}, make_pitches(74)}}),
              true);
    }
    {
        auto made = engrave::test::core_env().engine->create_document({.template_id = "Treble_Clef"});
        ASSERT_TRUE(made) << made.error().message.c_str();
        ASSERT_TRUE((*made)->edit(make_batch(engrave::AddPart{"drumset"})));
        cover("EnterDrums", **made,
              make_batch(engrave::EnterDrums{engrave::RelativePosition{engrave::MeasureIndex{0}, 1, 0, {0, 1}},
                                             {1, 4},
                                             loia::Vec<engrave::DrumKey>::of(engrave::DrumKey{36}, engrave::DrumKey{42})}),
              true);
    }
    {
        auto doc = open_golden("linked_parts.mscx");
        ASSERT_TRUE(doc);
        const auto note_id = engrave::harness::find_id(**doc, "Note");
        cover("SetPitch", **doc, make_batch(engrave::SetPitch{note_id, 73, 21}));
    }
    {
        auto doc = open_golden("hairpins_and_repeats.mscx");
        ASSERT_TRUE(doc);
        const auto chord_id = engrave::harness::find_id(**doc, "Chord");
        cover("SetDuration", **doc, make_batch(engrave::SetDuration{chord_id, {1, 2}}), true);
    }
    {
        auto doc = open_golden("layout_elements.mscx");
        ASSERT_TRUE(doc);
        const auto chord_id = engrave::harness::find_id(**doc, "Chord");
        cover("Remove", **doc, make_batch(engrave::Remove{chord_id}), true);
    }

    // --- PartOps (5) ---
    {
        auto doc = open_golden("linked_parts.mscx");
        ASSERT_TRUE(doc);
        const auto part0 = engrave::from_engine(master_of(**doc).parts().front()->eid());
        const auto staff1 = engrave::from_engine(master_of(**doc).staff(1)->eid());
        cover("AddPart", **doc, make_batch(engrave::AddPart{"piano", engrave::Ref{part0}}));
        cover("RemoveStaff", **doc, make_batch(engrave::RemoveStaff{staff1}), true);
    }
    {
        auto doc = open_golden("chordline_path.mscx");
        ASSERT_TRUE(doc);
        const auto part1 = engrave::from_engine(master_of(**doc).parts()[1]->eid());
        cover("RemovePart", **doc, make_batch(engrave::RemovePart{part1}), true);
    }
    {
        auto doc = open_golden("hairpins_and_repeats.mscx");
        ASSERT_TRUE(doc);
        const auto part0 = engrave::from_engine(master_of(**doc).parts().front()->eid());
        cover("AddStaff", **doc, make_batch(engrave::AddStaff{part0}), true);
    }
    {
        auto doc = open_golden("custom_part_name.mscx");
        ASSERT_TRUE(doc);
        const auto part0 = engrave::from_engine(master_of(**doc).parts().front()->eid());
        cover("GenerateExcerpts", **doc, make_batch(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::Ref{part0})}), true);
    }

    // --- PropertyOps (3) ---
    {
        auto doc = open_golden("linked_parts.mscx");
        ASSERT_TRUE(doc);
        const auto note_id = engrave::harness::find_id(**doc, "Note");
        const auto chord_id = engrave::harness::find_id(**doc, "Chord");
        const auto ex0 = engrave::from_engine(master_of(**doc).excerpts().front()->excerpt_score()->eid());
        cover("SetProperty", **doc,
              make_batch(engrave::SetProperty{note_id, "color", engrave::Color{255, 0, 0}},
                         engrave::SetProperty{chord_id, "visible", false}));
        cover("SetStyle", **doc,
              make_batch(engrave::SetStyle{loia::nullopt, "spatium", 2.25}, engrave::SetStyle{loia::nullopt, "concertPitch", true},
                         engrave::SetStyle{loia::nullopt, "musicalSymbolFont", loia::String("Bravura")},
                         engrave::SetStyle{engrave::ScoreSel{ex0}, "pageWidth", 9.5}),
              true);
    }
    {
        auto doc = open_golden("hairpins_and_repeats.mscx");
        ASSERT_TRUE(doc);
        const auto dyn_id = engrave::harness::find_id(**doc, "Dynamic");
        ASSERT_TRUE((*doc)->edit(make_batch(engrave::SetProperty{dyn_id, "visible", false})));
        cover("ResetProperty", **doc, make_batch(engrave::ResetProperty{dyn_id, "visible"}));
    }

    // --- SpannerOps (5) ---
    {
        auto doc = open_golden("hairpins_and_repeats.mscx");
        ASSERT_TRUE(doc);
        const auto [cr0, cr1] = find_neighbour_crs(**doc);
        const auto tie_note = find_tiable_note_id(**doc);
        ASSERT_NE(tie_note, (engrave::ElementId{}));
        cover("AddSpanner", **doc,
              make_batch(engrave::AddSpanner{"Slur", cr0, cr1, {}},
                         engrave::AddSpanner{"HairPin", cr0, cr1, Props::of(Prop{"offset", engrave::Point{0.5, 1.5}})},
                         engrave::AddSpanner{"Ottava", cr0, cr1, {}}));
        cover("AddSpannerToBarEnd", **doc,
              make_batch(engrave::AddSpannerToBarEnd{"HairPin", cr0, engrave::MeasureEnd{first_measure_id(**doc, 0)}, {}}));
        cover("AddTie", **doc, make_batch(engrave::AddTie{tie_note}), true);
    }
    {
        auto doc = open_golden("custom_part_name.mscx");
        ASSERT_TRUE(doc);
        cover("AddVolta", **doc,
              make_batch(engrave::AddVolta{first_measure_id(**doc, 1), first_measure_id(**doc, 1), loia::Vec<loia::i32>::of(1), true}),
              true);
    }
    {
        auto doc = open_golden("chordline_path.mscx");
        ASSERT_TRUE(doc);
        const auto chord_id = engrave::harness::find_id(**doc, "Chord");
        cover("AddTuplet", **doc, make_batch(engrave::AddTuplet{chord_id, chord_id, 3, 2}), true);
    }

    // --- TextOps (2) ---
    {
        auto doc = open_golden("linked_parts.mscx");
        ASSERT_TRUE(doc);
        const engrave::RelativePosition beat0{engrave::MeasureIndex{0}, 0, 0, {0, 1}};
        cover("AddText", **doc,
              make_batch(engrave::AddText{beat0, "staff", "dolce"}, engrave::AddText{beat0, "system", "Section A"},
                         engrave::AddText{beat0, "tempo", "Allegro"}, engrave::AddText{beat0, "lyrics_odd", "la"}));
    }
    {
        auto doc = open_golden("hairpins_and_repeats.mscx");
        ASSERT_TRUE(doc);
        const engrave::RelativePosition beat0{engrave::MeasureIndex{0}, 0, 0, {0, 1}};
        const auto chord_id = engrave::harness::find_id(**doc, "Chord");
        cover("Add", **doc,
              make_batch(engrave::Add{chord_id, "Articulation", Props::of(Prop{"symbol", engrave::Enum{"articAccentAbove"}})},
                         engrave::Add{beat0, "Fermata", Props::of(Prop{"symbol", engrave::Enum{"fermataAbove"}})},
                         engrave::Add{beat0, "Dynamic", Props::of(Prop{"text", loia::String("ff")})},
                         engrave::Add{beat0, "Harmony", Props::of(Prop{"text", loia::String("Cmaj7")})}),
              true);
    }

    // Verify all 28 distinct API op names were swept (InsertMeasures(VBox) is a bonus subcase, so erase it before counting).
    covered_ops.erase("InsertMeasures(VBox)");
    EXPECT_EQ(covered_ops.size(), 28u);
}

TEST(ScoreCheckpointTest, AllRegisteredHarnessCasesAtomicRollback) {
    const auto &cases = engrave::harness::registered_cases();
    ASSERT_FALSE(cases.empty());
    for (const auto &op_case : cases) {
        auto doc = open_golden(op_case.fixture);
        ASSERT_TRUE(doc) << op_case.name;
        engrave::Batch batch = op_case.make(**doc);
        verify_atomic_rollback(**doc, loia::move(batch), op_case.name, false);
    }
}

TEST(ScoreCheckpointTest, ComplexMultiOpStaveSharingBendsExcerptsAndMidBatchException) {
    using Prop = loia::Pair<loia::String, engrave::Value>;
    using Props = loia::Vec<Prop>;

    // A. Complex chained multi-op batch with OpRef chaining, style changes, excerpts, tuplets, spanners, and 14 MiB meta_tags_ COW.
    {
        auto doc = open_golden("hairpins_and_repeats.mscx");
        ASSERT_TRUE(doc);
        MasterScore &master = master_of(**doc);
        master.meta_tags()["large metadata"] = loia::String::repeated('&', 14 * 1024 * 1024);
        const char *const orig_meta_ptr = static_cast<const Score &>(master).meta_tags().at("large metadata").data();

        const auto part0 = engrave::from_engine(master.parts().front()->eid());
        const auto m0 = first_measure_id(**doc, 0);
        const auto m1 = first_measure_id(**doc, 1);
        const engrave::RelativePosition m0_b0{engrave::MeasureIndex{0}, 0, 0, {0, 1}};
        const engrave::RelativePosition m1_b0{engrave::MeasureIndex{1}, 0, 0, {0, 1}};

        engrave::Batch batch = make_batch(
            engrave::InsertMeasures{loia::nullopt, 2}, engrave::EnterNotes{m1_b0, {1, 4}, make_pitches(60, 64, 67)},
            engrave::AddGraceChord{engrave::OpRef{1, 0}, engrave::GraceEntry{engrave::GraceKind::Acciaccatura, {1, 8}, make_pitches(62)}},
            engrave::Add{engrave::OpRef{1, 0}, "Articulation", Props::of(Prop{"symbol", engrave::Enum{"articStaccatoAbove"}})},
            engrave::SetProperty{engrave::OpRef{3, 0}, "color", engrave::Color{200, 30, 40}},
            engrave::Add{m0_b0, "Harmony", Props::of(Prop{"text", loia::String("Dm7")})}, engrave::AddText{m0_b0, "system", "A"},
            engrave::SetStyle{loia::nullopt, "spatium", 2.1}, engrave::SetStyle{loia::nullopt, "concertPitch", true},
            engrave::SetLayoutBreak{m0, "page", true}, engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::Ref{part0})},
            engrave::AddVolta{m1, m1, loia::Vec<loia::i32>::of(1), true});

        // Note: verify_atomic_rollback uses native_source_bytes, which would hit the 64 MiB XML limit on 14 MiB '&'.
        // Verify COW pointer + structural/DOM invariants directly under 14 MiB metadata, then drop metadata and verify exact MSCX!
        for (Score *sc : master.score_list()) sc->ensure_layout();
        const uint64_t baseline_live = master.dom_pool()->total_live();
        const uint32_t baseline_links = master.link_pool()->live_group_count();
        const size_t baseline_eids = master.eid_register()->size();
        const size_t baseline_excerpts = master.excerpts().size();
        const size_t baseline_measures = master.nmeasures();
        const loia::u64 baseline_rev = (*doc)->revision();

        batch.ops.push_back(runtime_fail_op(0));
        const auto res = (*doc)->edit(batch, engrave::EditOptions{.expected_revision = baseline_rev});
        ASSERT_TRUE(res) << res.error().message.c_str();
        ASSERT_TRUE(res->rejection);
        EXPECT_EQ(res->rejection->op_index, batch.ops.size() - 1);
        EXPECT_FALSE(res->rejection->error.poisoned);
        EXPECT_EQ((*doc)->revision(), baseline_rev);
        EXPECT_EQ(master.dom_pool()->total_live(), baseline_live);
        EXPECT_EQ(master.link_pool()->live_group_count(), baseline_links);
        EXPECT_EQ(master.eid_register()->size(), baseline_eids);
        EXPECT_EQ(master.excerpts().size(), baseline_excerpts);
        EXPECT_EQ(master.nmeasures(), baseline_measures);
        EXPECT_EQ(static_cast<const Score &>(master).meta_tags().at("large metadata").data(), orig_meta_ptr);

        master.meta_tags().erase("large metadata");
        batch.ops.pop_back();
        verify_atomic_rollback(**doc, loia::move(batch), "ComplexMultiOpChained", true);
    }

    // B. Excerpts: remove existing excerpt (via RemovePart on its master part) + mutate + add new excerpt in one failing batch.
    {
        auto doc = open_path(fixture_path("engrave/tests/data/write470/excerpts.mscx"));
        ASSERT_TRUE(doc);
        MasterScore &master = master_of(**doc);
        if (master.parts().size() < 2) {
            ASSERT_TRUE((*doc)->edit(make_batch(engrave::AddPart{"violin", loia::nullopt})));
        }
        ASSERT_GE(master.parts().size(), 2u);
        ASSERT_FALSE(master.excerpts().empty());
        Excerpt *orig_ex0 = master.excerpts().front();
        Score *orig_ex0_score = orig_ex0->excerpt_score();
        const auto master_part0 = engrave::from_engine(master.parts().front()->eid());
        const auto master_part1 = engrave::from_engine(master.parts()[1]->eid());
        const auto master_note = engrave::harness::find_id(**doc, "Note");

        engrave::Batch batch =
            make_batch(engrave::SetProperty{master_note, "color", engrave::Color{10, 20, 30}}, engrave::RemovePart{master_part0},
                       engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::Ref{master_part1})});
        verify_atomic_rollback(**doc, loia::move(batch), "ExcerptsRemoveAddMutate", true);
        EXPECT_EQ(master.excerpts().front(), orig_ex0);
        EXPECT_EQ(master.excerpts().front()->excerpt_score(), orig_ex0_score);
    }

    // C. Stave sharing fixture rollback.
    {
        auto doc = open_path(fixture_path("engrave/tests/data/write470/shared_parts.source.mscx"));
        ASSERT_TRUE(doc);
        const auto note_id = engrave::harness::find_id(**doc, "Note");
        engrave::Batch batch =
            make_batch(engrave::InsertMeasures{first_measure_id(**doc, 0), 1}, engrave::SetPitch{note_id, 65},
                       engrave::SetProperty{note_id, "color", engrave::Color{255, 0, 0}}, engrave::SetStyle{loia::nullopt, "spatium", 2.0});
        verify_atomic_rollback(**doc, loia::move(batch), "StaveSharingRollback", true);
    }

    // D. Guitar bends / tab / grace prebend fixture rollback.
    {
        auto doc = open_golden("tab_grace_prebend.mscx");
        ASSERT_TRUE(doc);
        const auto note_id = engrave::harness::find_id(**doc, "Note");
        const auto chord_id = engrave::harness::find_id(**doc, "Chord");
        engrave::Batch batch = make_batch(engrave::InsertMeasures{first_measure_id(**doc, 0), 1},
                                          engrave::SetProperty{note_id, "color", engrave::Color{0, 128, 255}},
                                          engrave::SetStyle{loia::nullopt, "staffDistance", 11.0}, engrave::Remove{chord_id});
        verify_atomic_rollback(**doc, loia::move(batch), "TabGracePrebendRollback", true);
    }

    // E. Mid-batch engine std::runtime_error (SetTimeSig non-representable 1/5 throws std::runtime_error mid-rewrite).
    {
        auto doc = open_golden("hairpins_and_repeats.mscx");
        ASSERT_TRUE(doc);
        const auto note_id = engrave::harness::find_id(**doc, "Note");
        const auto m1 = first_measure_id(**doc, 1);
        engrave::Batch batch =
            make_batch(engrave::InsertMeasures{loia::nullopt, 2}, engrave::SetProperty{note_id, "color", engrave::Color{255, 0, 0}},
                       engrave::SetTimeSig{m1, {1, 5}});
        verify_atomic_rollback(**doc, loia::move(batch), "MidBatchStdRuntimeError", true, false);
    }
}

TEST(ScoreCheckpointTest, SixOpFamiliesAtomicRollbackExactParity) {
    using Prop = loia::Pair<loia::String, engrave::Value>;
    using Props = loia::Vec<Prop>;

    struct FamilyCase {
        const char *name;
        const char *fixture;
        loia::UniqueFn<engrave::Batch(engrave::Document &) const> make;
    };

    const std::array<FamilyCase, 6> cases{{
        {"Measures", "hairpins_and_repeats.mscx",
         [](engrave::Document &doc) {
             return make_batch(
                 engrave::InsertMeasures{first_measure_id(doc, 0), 1}, engrave::SetRepeatBarlines{engrave::MeasureIndex{1}, true, true, 3},
                 engrave::SetTimeSig{engrave::MeasureIndex{1}, {3, 4}}, engrave::SetKeySig{engrave::MeasureIndex{0}, -2, loia::nullopt},
                 engrave::InsertClef{engrave::RelativePosition{engrave::MeasureIndex{1}, 0, 0, {0, 1}}, "F"},
                 engrave::SetLayoutBreak{engrave::MeasureIndex{0}, "line", true});
         }},
        {"Notes", "chordline_path.mscx",
         [](engrave::Document &doc) {
             const auto chord_id = engrave::harness::find_id(doc, "Chord");
             const auto note_id = engrave::harness::find_id(doc, "Note");
             return make_batch(
                 engrave::EnterNotes{engrave::RelativePosition{engrave::MeasureIndex{0}, 0, 0, {3, 4}}, {1, 2}, make_pitches(65)},
                 engrave::AddGraceChord{chord_id, engrave::GraceEntry{engrave::GraceKind::Appoggiatura, {1, 8}, make_pitches(74)}},
                 engrave::SetPitch{note_id, 70}, engrave::SetDuration{chord_id, {1, 8}});
         }},
        {"PartsAndExcerpts", "linked_parts.mscx",
         [](engrave::Document &doc) {
             const auto part0 = engrave::from_engine(master_of(doc).parts().front()->eid());
             const auto staff1 = engrave::from_engine(master_of(doc).staff(1)->eid());
             return make_batch(engrave::AddPart{"flute", loia::nullopt}, engrave::RemoveStaff{staff1},
                               engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::Ref{part0})});
         }},
        {"PropertyAndStyle", "linked_parts.mscx",
         [](engrave::Document &doc) {
             const auto note_id = engrave::harness::find_id(doc, "Note");
             const auto chord_id = engrave::harness::find_id(doc, "Chord");
             const auto ex0 = engrave::from_engine(master_of(doc).excerpts().front()->excerpt_score()->eid());
             return make_batch(engrave::SetProperty{note_id, "color", engrave::Color{255, 0, 0}},
                               engrave::SetProperty{chord_id, "visible", false}, engrave::ResetProperty{note_id, "color"},
                               engrave::SetStyle{loia::nullopt, "spatium", 2.2}, engrave::SetStyle{loia::nullopt, "concertPitch", true},
                               engrave::SetStyle{loia::nullopt, "musicalSymbolFont", loia::String("Bravura")},
                               engrave::SetStyle{engrave::ScoreSel{ex0}, "pageWidth", 9.0});
         }},
        {"Spanners", "hairpins_and_repeats.mscx",
         [](engrave::Document &doc) {
             const auto [cr0, cr1] = find_neighbour_crs(doc);
             const auto tie_note = find_tiable_note_id(doc);
             return make_batch(engrave::AddSpanner{"Slur", cr0, cr1, {}},
                               engrave::AddSpannerToBarEnd{"HairPin", cr0, engrave::MeasureEnd{first_measure_id(doc, 0)}, {}},
                               engrave::AddVolta{first_measure_id(doc, 0), first_measure_id(doc, 0), loia::Vec<loia::i32>::of(1), true},
                               engrave::AddTie{tie_note});
         }},
        {"Text", "linked_parts.mscx",
         [](engrave::Document &doc) {
             const engrave::RelativePosition beat0{engrave::MeasureIndex{0}, 0, 0, {0, 1}};
             const auto chord_id = engrave::harness::find_id(doc, "Chord");
             return make_batch(engrave::AddText{beat0, "staff", "dolce"}, engrave::AddText{beat0, "system", "Intro"},
                               engrave::AddText{beat0, "tempo", "Andante"}, engrave::AddText{beat0, "lyrics_odd", "la"},
                               engrave::Add{chord_id, "Articulation", Props::of(Prop{"symbol", engrave::Enum{"articAccentAbove"}})},
                               engrave::Add{beat0, "Harmony", Props::of(Prop{"text", loia::String("G7")})});
         }},
    }};

    for (const auto &c : cases) {
        SCOPED_TRACE(c.name);
        // Open once and clone via MSCZ so both documents start with identical EIDs and bytes.
        auto seed = open_golden(c.fixture);
        ASSERT_TRUE(seed);
        const auto mscz = (*seed)->export_score({.format = engrave::Format::MSCZ});
        ASSERT_TRUE(mscz);
        auto doc_cp = engrave::test::core_env().engine->open(mscz->as_span());
        auto doc_named = engrave::test::core_env().engine->open(mscz->as_span());
        ASSERT_TRUE(doc_cp && doc_named);

        const OracleState baseline = capture_oracle(**doc_cp);
        const std::string baseline_semantic = engrave::harness::to_std(music::dump_json(music::semantic_dump(&master_of(**doc_cp)), 1));
        ASSERT_EQ(native_source_bytes(**doc_named), baseline.native_mscx);

        // Path 1: ScoreCheckpoint rollback via Document::edit(EditMode::Atomic).
        engrave::Batch cp_batch = c.make(**doc_cp);
        cp_batch.ops.push_back(runtime_fail_op(0));
        const auto cp_res = (*doc_cp)->edit(cp_batch, engrave::EditOptions{});
        ASSERT_TRUE(cp_res) << cp_res.error().message.c_str();
        ASSERT_TRUE(cp_res->rejection);
        EXPECT_EQ(cp_res->rejection->op_index, cp_batch.ops.size() - 1);

        const OracleState after_cp = capture_oracle(**doc_cp);
        const std::string cp_sem = engrave::harness::to_std(music::dump_json(music::semantic_dump(&master_of(**doc_cp)), 1));
        expect_oracle_equal(baseline, after_cp, c.name);
        EXPECT_EQ(cp_sem, baseline_semantic);
        ASSERT_TRUE(master_of(**doc_cp).sanity_check().has_value());

        // Path 2: Named MSCZ checkpoint -> Prefix commit of the same mutating ops -> restore_checkpoint.
        ASSERT_TRUE((*doc_named)->checkpoint("pre"));
        engrave::Batch named_batch = c.make(**doc_named);
        const auto committed = (*doc_named)->edit(named_batch, engrave::EditOptions{.mode = engrave::EditMode::Prefix});
        ASSERT_TRUE(committed) << committed.error().message.c_str();
        ASSERT_FALSE(committed->rejection) << committed->rejection->error.message.c_str();
        ASSERT_NE(native_source_bytes(**doc_named), baseline.native_mscx);
        const auto restored = (*doc_named)->restore_checkpoint("pre");
        ASSERT_TRUE(restored) << restored.error().message.c_str();

        const OracleState after_named = capture_oracle(**doc_named);
        const std::string named_sem = engrave::harness::to_std(music::dump_json(music::semantic_dump(&master_of(**doc_named)), 1));
        EXPECT_EQ(after_cp.native_mscx, after_named.native_mscx);
        EXPECT_EQ(after_cp.score_mscx, after_named.score_mscx);
        EXPECT_EQ(cp_sem, named_sem);
        EXPECT_EQ(after_cp.live_ids, after_named.live_ids);
        EXPECT_EQ(after_cp.midi_mapping, after_named.midi_mapping);
        EXPECT_EQ(after_cp.sigmap, after_named.sigmap);
        EXPECT_EQ(after_cp.automation, after_named.automation);
        EXPECT_EQ(after_cp.tempo_summary, after_named.tempo_summary);
        EXPECT_EQ(after_cp.styles, after_named.styles);
        EXPECT_EQ(after_cp.excerpts, after_named.excerpts);
    }
}

TEST(ScoreCheckpointTest, PoolSnapshotMonotonicGenerationAndExceptionSafety) {
    // 1. Generations for dead slots (Case A, Case B) and popped extra chunks must never regress on rollback.
    {
        int clear_calls = 0;
        int child_deletes = 0;
        TypedDomPool<SnapshotPoolPayload, 8> pool(ElementType::NOTE);

        // Fill 7 of 8 slots in chunk 0, leaving slot 7 unused and slot 2 freed (hole).
        loia::Vec<DomId> base_ids;
        for (int i = 0; i < 7; ++i) {
            auto [id, ptr] = pool.emplace(&clear_calls, &child_deletes, loia::format("base_{}", i), loia::Vec<int>{});
            ASSERT_NE(ptr, nullptr);
            base_ids.push_back(id);
        }
        pool.destroy(pool.get(base_ids[2]), base_ids[2].index());
        ASSERT_EQ(pool.chunk_count(), 1u);

        auto snap = pool.capture_snapshot();

        // Case A: allocate in hole (slot 2) and destroy it before rollback.
        auto [case_a_id, case_a_ptr] = pool.emplace(&clear_calls, &child_deletes, "case_a", loia::Vec<int>{});
        ASSERT_EQ(case_a_id.index(), 2u);
        pool.destroy(case_a_ptr, case_a_id.index());

        // Case B: allocate slot 2 again and slot 7 (still live at rollback).
        auto [case_b_hole_id, case_b_hole_ptr] = pool.emplace(&clear_calls, &child_deletes, "case_b_hole", loia::Vec<int>{});
        ASSERT_EQ(case_b_hole_id.index(), 2u);
        ASSERT_NE(case_b_hole_ptr, nullptr);
        auto [case_b_fresh_id, case_b_fresh_ptr] = pool.emplace(&clear_calls, &child_deletes, "case_b_fresh", loia::Vec<int>{});
        ASSERT_EQ(case_b_fresh_id.index(), 7u);
        ASSERT_NE(case_b_fresh_ptr, nullptr);

        // Extra chunk (chunk 1): allocate slot 8, then roll back so chunk 1 is popped.
        auto [extra_chunk_id, extra_chunk_ptr] = pool.emplace(&clear_calls, &child_deletes, "extra", loia::Vec<int>{});
        ASSERT_EQ(extra_chunk_id.index(), 8u);
        ASSERT_NE(extra_chunk_ptr, nullptr);
        ASSERT_EQ(pool.chunk_count(), 2u);

        pool.restore_snapshot(loia::move(snap));
        ASSERT_EQ(pool.chunk_count(), 1u);

        // Subsequent allocations reuse slot 2, slot 7, and chunk 1 slot 8, all with strictly higher generations.
        auto [next_hole_id, next_hole_ptr] = pool.emplace(&clear_calls, &child_deletes, "after_hole", loia::Vec<int>{});
        ASSERT_NE(next_hole_ptr, nullptr);
        EXPECT_EQ(next_hole_id.index(), 2u);
        EXPECT_GT(next_hole_id.generation(), case_a_id.generation());
        EXPECT_GT(next_hole_id.generation(), case_b_hole_id.generation());
        EXPECT_EQ(pool.get(case_a_id), nullptr);
        EXPECT_EQ(pool.get(case_b_hole_id), nullptr);

        auto [next_fresh_id, next_fresh_ptr] = pool.emplace(&clear_calls, &child_deletes, "after_fresh", loia::Vec<int>{});
        ASSERT_NE(next_fresh_ptr, nullptr);
        EXPECT_EQ(next_fresh_id.index(), 7u);
        EXPECT_GT(next_fresh_id.generation(), case_b_fresh_id.generation());
        EXPECT_EQ(pool.get(case_b_fresh_id), nullptr);

        auto [next_extra_id, next_extra_ptr] = pool.emplace(&clear_calls, &child_deletes, "after_extra", loia::Vec<int>{});
        ASSERT_NE(next_extra_ptr, nullptr);
        EXPECT_EQ(next_extra_id.index(), 8u);
        EXPECT_GT(next_extra_id.generation(), extra_chunk_id.generation());
        EXPECT_EQ(pool.get(extra_chunk_id), nullptr);

        loia::Vec<DomId> all_live;
        pool.for_each_live([&](DomId id, SnapshotPoolPayload &) { all_live.push_back(id); });
        for (DomId id : all_live) pool.destroy(pool.get(id), id.index());
        EXPECT_TRUE(pool.empty());
    }

    // 2. Case C copy_construct throw must leave live_mask / live_count consistent so teardown never double-destroys.
    {
        struct ThrowingPayload {
            int *throw_after = nullptr;
            int *live_instances = nullptr;
            int value = 0;

            ThrowingPayload(int *ta, int *live, int v) : throw_after(ta), live_instances(live), value(v) { ++(*live_instances); }

            ThrowingPayload(const ThrowingPayload &other)
                : throw_after(other.throw_after), live_instances(other.live_instances), value(other.value) {
                if (throw_after && *throw_after >= 0) {
                    if (*throw_after == 0) throw std::bad_alloc();
                    --(*throw_after);
                }
                ++(*live_instances);
            }

            ~ThrowingPayload() noexcept { --(*live_instances); }
        };

        int throw_after = -1;
        int live_instances = 0;
        TypedDomPool<ThrowingPayload, 8> pool(ElementType::NOTE);
        for (int i = 0; i < 4; ++i) {
            auto [id, ptr] = pool.emplace(&throw_after, &live_instances, i);
            ASSERT_NE(ptr, nullptr);
        }
        auto snap = pool.capture_snapshot();
        ASSERT_EQ(live_instances, 8);

        // Throw on the 2nd Case C copy construction during restore_snapshot.
        throw_after = 1;
        EXPECT_THROW(pool.restore_snapshot(loia::move(snap)), std::bad_alloc);
        snap.reset();

        // Remaining live slots (slots 0, 2, 3) tear down cleanly with exact instance accounting.
        EXPECT_EQ(pool.live_count(), 3u);
        loia::Vec<DomId> remaining;
        pool.for_each_live([&](DomId id, ThrowingPayload &) { remaining.push_back(id); });
        EXPECT_EQ(remaining.size(), 3u);
        for (DomId id : remaining) pool.destroy(pool.get(id), id.index());
        EXPECT_TRUE(pool.empty());
        EXPECT_EQ(live_instances, 0);
    }
}

TEST(ScoreCheckpointTest, RollbackWithPreExistingDetachedRootsFromNormalization) {
    // Subcase A: Pre-existing deferred root in MutationSession::detached_roots before a failing Atomic batch
    // must be flushed prior to checkpoint capture so it is never resurrected orphaned on rollback.
    {
        auto doc = open_golden("hairpins_and_repeats.mscx");
        ASSERT_TRUE(doc);
        MasterScore &master = master_of(**doc);
        master.ensure_layout();
        ASSERT_TRUE(master.sanity_check().has_value());

        const uint64_t baseline_live = master.dom_pool()->total_live();
        const size_t baseline_eids = master.eid_register()->size();

        StaffText *orphan = Factory::create_staff_text(master.dummy());
        ASSERT_NE(orphan, nullptr);
        ASSERT_EQ(orphan->pool_kind(), DomPoolKind::AuthoredPool);
        const DomId orphan_id = orphan->dom_id();
        defer_root(*orphan, master.eid_register()->enroll(*orphan));
        ASSERT_EQ(master.dom_pool()->total_live(), baseline_live + 1);
        ASSERT_FALSE(master.mutation_session()->detached_roots.empty());

        const auto res = (*doc)->edit(make_batch(engrave::InsertMeasures{loia::nullopt, 1}, runtime_fail_op(0)), engrave::EditOptions{});
        ASSERT_TRUE(res) << res.error().message.c_str();
        ASSERT_TRUE(res->rejection);
        EXPECT_FALSE(res->rejection->error.poisoned);

        EXPECT_EQ(master.dom_pool()->get_object(orphan_id), nullptr);
        EXPECT_EQ(master.dom_pool()->total_live(), baseline_live);
        EXPECT_EQ(master.eid_register()->size(), baseline_eids);
        EXPECT_TRUE(master.mutation_session()->detached_roots.empty());
        master.ensure_layout();
        ASSERT_TRUE(master.sanity_check().has_value());
    }

    // Subcase B: ScopedDeferCleanupDetached keeps a detached Excerpt* alive if layout triggers
    // CmdStateLocker::~CmdStateLocker -> cleanup_detached() mid-batch before rollback.
    {
        auto doc = open_path(fixture_path("engrave/tests/data/write470/excerpts.mscx"));
        ASSERT_TRUE(doc);
        MasterScore &master = master_of(**doc);
        master.ensure_layout();
        ASSERT_FALSE(master.excerpts().empty());
        Excerpt *orig_ex0 = master.excerpts().front();
        Score *orig_ex0_score = orig_ex0->excerpt_score();
        ASSERT_NE(orig_ex0_score, nullptr);
        const size_t baseline_excerpts = master.excerpts().size();
        const uint64_t baseline_live = master.dom_pool()->total_live();

        ScoreCheckpoint cp = ScoreCheckpoint::capture(master);
        {
            ScopedDeferCleanupDetached defer_cleanup(master.mutation_session());
            master.mutation_session()->begin();
            mutate_excerpt_membership(orig_ex0, false);
            ASSERT_EQ(master.excerpts().size(), baseline_excerpts - 1);
            ASSERT_FALSE(master.mutation_session()->detached_roots.empty());

            // Force a full layout pass mid-batch; CmdStateLocker::~CmdStateLocker calls cleanup_detached().
            master.set_layout_all();
            master.ensure_layout();
            EXPECT_FALSE(master.mutation_session()->detached_roots.empty());

            loia::move(cp).rollback(master);
            master.mutation_session()->end_for_rollback();
        }

        ASSERT_EQ(master.excerpts().size(), baseline_excerpts);
        EXPECT_EQ(master.excerpts().front(), orig_ex0);
        EXPECT_EQ(master.excerpts().front()->excerpt_score(), orig_ex0_score);
        EXPECT_EQ(master.dom_pool()->total_live(), baseline_live);
        master.ensure_layout();
        orig_ex0_score->ensure_layout();
        ASSERT_TRUE(master.sanity_check().has_value());
    }
}

TEST(ScoreCheckpointTest, RollbackWithPendingLayoutPostponedDeletions) {
    auto doc = open_golden("hairpins_and_repeats.mscx");
    ASSERT_TRUE(doc);
    MasterScore &master = master_of(**doc);
    master.ensure_layout();
    ASSERT_TRUE(master.sanity_check().has_value());
    auto *lds = master.layout_data_store();
    ASSERT_NE(lds, nullptr);

    const uint64_t baseline_authored_live = master.dom_pool()->total_live();

    // Subcase A: LayoutPool item parked in postponed_deletions_ BEFORE capture is flushed cleanly.
    {
        Clef *pre_clef = nullptr;
        {
            ScopedLayoutAllocation layout_alloc(&master);
            pre_clef = Factory::create_clef(master.dummy());
        }
        ASSERT_NE(pre_clef, nullptr);
        ASSERT_EQ(pre_clef->pool_kind(), DomPoolKind::LayoutPool);
        const DomId pre_id = pre_clef->dom_id();
        pre_clef->delete_later();
        ASSERT_EQ(lds->dom_pool().get_object(pre_id), pre_clef);

        const auto res = (*doc)->edit(make_batch(engrave::InsertMeasures{loia::nullopt, 1}, runtime_fail_op(0)), engrave::EditOptions{});
        ASSERT_TRUE(res) << res.error().message.c_str();
        ASSERT_TRUE(res->rejection);
        EXPECT_EQ(lds->dom_pool().get_object(pre_id), nullptr);
        EXPECT_EQ(lds->dom_pool().total_live(), 0u);
        EXPECT_EQ(master.dom_pool()->total_live(), baseline_authored_live);
    }

    // Subcase B: LayoutPool and AuthoredPool items parked in postponed_deletions_ MID-BATCH before rollback.
    {
        master.ensure_layout();
        ScoreCheckpoint cp = ScoreCheckpoint::capture(master);
        master.mutation_session()->begin();

        Clef *mid_layout_clef = nullptr;
        {
            ScopedLayoutAllocation layout_alloc(&master);
            mid_layout_clef = Factory::create_clef(master.dummy());
        }
        ASSERT_NE(mid_layout_clef, nullptr);
        ASSERT_EQ(mid_layout_clef->pool_kind(), DomPoolKind::LayoutPool);
        const DomId mid_layout_id = mid_layout_clef->dom_id();
        mid_layout_clef->delete_later();

        StaffText *mid_authored = Factory::create_staff_text(master.dummy());
        ASSERT_NE(mid_authored, nullptr);
        ASSERT_EQ(mid_authored->pool_kind(), DomPoolKind::AuthoredPool);
        mid_authored->delete_later();

        loia::move(cp).rollback(master);
        master.mutation_session()->end_for_rollback();

        EXPECT_EQ(lds->dom_pool().get_object(mid_layout_id), nullptr);
        EXPECT_EQ(lds->dom_pool().total_live(), 0u);
        EXPECT_EQ(master.dom_pool()->total_live(), baseline_authored_live);
        EXPECT_TRUE(master.cmd_state().take_postponed_deletions().empty());
        master.ensure_layout();
        ASSERT_TRUE(master.sanity_check().has_value());
    }
}

TEST(ScoreCheckpointTest, RollbackPurgesLayoutSideSlotsFromEidRegister) {
    // Subcase A: Enrolled layout-owned Page destroyed by LayoutDataStore::clear() on rollback.
    {
        auto doc = open_golden("hairpins_and_repeats.mscx");
        ASSERT_TRUE(doc);
        MasterScore &master = master_of(**doc);
        master.ensure_layout();
        ASSERT_FALSE(master.pages().empty());

        const SourceHandle master_handle = master.eid_register()->handle_of(&master);
        ASSERT_TRUE(master_handle.is_valid());

        Page *layout_page = master.pages().front();
        ASSERT_NE(layout_page, nullptr);
        ASSERT_EQ(layout_page->pool_kind(), DomPoolKind::LayoutPool);
        const SourceHandle page_handle = master.eid_register()->enroll(*layout_page);
        const EID page_eid = master.eid_register()->new_eid_for_item(layout_page);
        ASSERT_TRUE(page_handle.is_valid());
        ASSERT_EQ(page_handle.id.type(), ElementType::INVALID);
        ASSERT_EQ(master.eid_register()->item_from_handle(page_handle), layout_page);
        ASSERT_EQ(master.eid_register()->item_from_eid(page_eid), layout_page);

        const auto res = (*doc)->edit(make_batch(engrave::InsertMeasures{loia::nullopt, 1}, runtime_fail_op(0)), engrave::EditOptions{});
        ASSERT_TRUE(res) << res.error().message.c_str();
        ASSERT_TRUE(res->rejection);

        EXPECT_EQ(master.eid_register()->item_from_handle(page_handle), nullptr);
        EXPECT_EQ(master.eid_register()->item_from_eid(page_eid), nullptr);
        EXPECT_EQ(master.eid_register()->item_from_handle(master_handle), &master);
        for (const auto &[eid, obj] : master.eid_register()->entries()) {
            ASSERT_NE(obj, nullptr) << eid.to_string().c_str();
            ASSERT_NE(obj->type_name(), nullptr);
            EXPECT_NE(obj->type_name()[0], '\0');
        }
        master.ensure_layout();
        ASSERT_TRUE(master.sanity_check().has_value());
    }

    // Subcase B: Enrolled clone_layout() copy from MMRest layout destroyed on rollback.
    {
        auto doc = open_path(fixture_path("tests/data/inputs/mmr-boundary.mscx"));
        ASSERT_TRUE(doc);
        MasterScore &master = master_of(**doc);
        master.ensure_layout();

        const EngravingItem *layout_clone = nullptr;
        for (Measure *m = master.first_measure(); m && !layout_clone; m = m->next_measure()) {
            for (Segment *s = m->first(); s && !layout_clone; s = s->next()) {
                for (EngravingItem *el : s->elist()) {
                    if (!el) continue;
                    if (const EngravingItem *copy = master.layout_copy(*el)) {
                        layout_clone = copy;
                        break;
                    }
                }
            }
        }
        ASSERT_NE(layout_clone, nullptr);
        ASSERT_EQ(layout_clone->pool_kind(), DomPoolKind::LayoutPool);

        const SourceHandle clone_handle = master.eid_register()->enroll(*const_cast<EngravingItem *>(layout_clone));
        const EID clone_eid = master.eid_register()->new_eid_for_item(layout_clone);
        ASSERT_TRUE(clone_handle.is_valid());
        ASSERT_EQ(clone_handle.id.type(), ElementType::INVALID);
        ASSERT_EQ(master.eid_register()->item_from_handle(clone_handle), layout_clone);
        ASSERT_EQ(master.eid_register()->item_from_eid(clone_eid), layout_clone);

        const auto res = (*doc)->edit(make_batch(engrave::InsertMeasures{loia::nullopt, 1}, runtime_fail_op(0)), engrave::EditOptions{});
        ASSERT_TRUE(res) << res.error().message.c_str();
        ASSERT_TRUE(res->rejection);

        EXPECT_EQ(master.eid_register()->item_from_handle(clone_handle), nullptr);
        EXPECT_EQ(master.eid_register()->item_from_eid(clone_eid), nullptr);
        for (const auto &[eid, obj] : master.eid_register()->entries()) {
            ASSERT_NE(obj, nullptr) << eid.to_string().c_str();
            ASSERT_NE(obj->type_name(), nullptr);
            EXPECT_NE(obj->type_name()[0], '\0');
        }
        master.ensure_layout();
        ASSERT_TRUE(master.sanity_check().has_value());
    }
}
