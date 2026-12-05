/* SPDX-License-Identifier: GPL-3.0-only */

#include <cstdint>
#include <string>

#include <gtest/gtest.h>
#include <loia/box.h>
#include <loia/optional.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "engraving/automation/automationdata.h"
#include "engraving/automation/automationtypes.h"
#include "engraving/dom/accidental.h"
#include "engraving/dom/beam.h"
#include "engraving/dom/chord.h"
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
#include "engraving/dom/part.h"
#include "engraving/dom/realizedharmony.h"
#include "engraving/dom/rest.h"
#include "engraving/dom/score.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/slur.h"
#include "engraving/dom/staff.h"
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
