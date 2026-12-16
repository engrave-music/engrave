/* SPDX-License-Identifier: GPL-3.0-only */

#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave.score.dom;
import engrave.render;
import engrave.score.editing;
import engrave.api.internal;
import engrave.test_core;

using namespace engrave::score;
using namespace read_test;

namespace {

TEST("InstrumentChannel/LinksRebindOnMoveSwapAndEndpointDestruction") {
    InstrChannel a, b, x, y;
    PartChannelSettingsLink first(&a, &x, false);
    PartChannelSettingsLink second(&b, &y, true);
    PartChannelSettingsLink moved(loia::move(first));
    CHECK(!first.bound_channel());
    CHECK(moved.bound_channel() == &x);
    moved = loia::move(second);
    CHECK(moved.bound_channel() == &y);
    CHECK(second.bound_channel() == &x);
    a.set_volume(42);
    b.set_volume(71);
    CHECK(x.volume() == 42);
    CHECK(y.volume() == 71);
    swap(moved, second);
    CHECK(moved.bound_channel() == &x);
    CHECK(second.bound_channel() == &y);
    InstrChannel copy(a);
    copy.set_volume(21);
    CHECK(x.volume() == 42);
    a = copy;
    a.set_volume(23);
    CHECK(x.volume() == 23);
    {
        InstrChannel temporary;
        moved = PartChannelSettingsLink(&a, &temporary, false);
        second = PartChannelSettingsLink(&temporary, &y, true);
        a.set_volume(51);
        CHECK(temporary.volume() == 51);
        CHECK(y.volume() == 51);
    }
    CHECK(!moved.bound_channel());
    CHECK(second.bound_channel() == &y);
    swap(moved, second);
    a.set_volume(33);
    CHECK(y.volume() == 51);
    CHECK(x.volume() == 23);
}

TEST("InstrumentTemplate/CopyAndAssignmentOwnDrumsetAndArticulations") {
    InstrumentTemplate source;
    source.drumset = loia::make_box<Drumset>();
    (*source.drumset)->set_percussion_panel_columns(7);
    source.midi_articulations.emplace_back("accent", "Accent", 12, 90);

    InstrumentTemplate copied(source);
    InstrumentTemplate assigned;
    assigned.drumset = loia::make_box<Drumset>();
    assigned.midi_articulations.emplace_back("other", "", 0, 0);
    assigned = source;
    (*source.drumset)->set_percussion_panel_columns(2);
    source.midi_articulations.front().velocity = 0;
    for (const auto *dest : loia::Array{&copied, &assigned}) {
        REQUIRE(dest->drumset);
        CHECK(dest->drumset->get() != source.drumset->get());
        CHECK((*dest->drumset)->percussion_panel_columns() == 7u);
        REQUIRE(dest->midi_articulations.size() == 1u);
        CHECK(dest->midi_articulations.front().name == "accent");
        CHECK(dest->midi_articulations.front().velocity == 12);
    }
    source.drumset.reset();
    assigned = source;
    CHECK(!assigned.drumset);
}

TEST("InstrumentList/MissingWritableLookupCannotChangeFallback") {
    InstrumentList first, second;
    const InstrumentList &read_first = first;
    const InstrumentList &read_second = second;
    REQUIRE(read_first.instrument(0));
    const auto initial = read_first.instrument(0)->track_name();
    CHECK(first.instrument(0) == nullptr);
    Instrument instrument;
    first.set_instrument(&instrument, 10);
    CHECK(first.instrument(9) == nullptr);
    REQUIRE(first.instrument(10) == &instrument);
    first.instrument(10)->set_track_name("Solo");
    CHECK(read_first.instrument(9)->track_name() == initial);
    CHECK(read_second.instrument(10)->track_name() == initial);
    CHECK(second.instrument(10) == nullptr);
}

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

loia::String export_mscx_bytes(engrave::Document &doc) {
    auto exported = doc.export_score({.format = engrave::Format::MSCX});
    CHECK(exported, "{}", (exported ? "" : exported.error().message.c_str()));
    if (!exported) return {};
    return loia::String(reinterpret_cast<const char *>(exported->data()), exported->size());
}

loia::String fixture_path(loia::StrView rel) { return engrave::fs::join(engrave::test::source_root(), rel); }

} // namespace

TEST("ScoreCheckpointTest/PoolSnapshotCasesABCDCommitDropAndMultiChunk") {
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
        REQUIRE(ptr != nullptr);
        initial_ids.push_back(id);
    }

    // Create holes (Case A dead-in-both candidates & slots to be reused for Case B).
    for (loia::usize idx : {1u, 5u, 9u, 14u}) {
        auto *ptr = pool.get(initial_ids[idx]);
        REQUIRE(ptr != nullptr);
        pool.destroy(ptr, initial_ids[idx].index());
    }
    CHECK(pool.live_count() == 16u);
    CHECK(pool.chunk_count() == 3u);
    CHECK(child_deletes == 4);

    // Commit-drop test: capture and immediately destroy snapshot without restoring.
    {
        auto commit_snap = pool.capture_snapshot();
        CHECK(commit_snap.live_count == 16u);
    }
    CHECK(clear_calls == 16);
    CHECK(child_deletes == 4);
    CHECK(pool.live_count() == 16u);

    // Capture rollback snapshot.
    clear_calls = 0;
    auto snap = pool.capture_snapshot();

    // Case C: mutate surviving slots in place.
    for (loia::usize idx : {0u, 8u, 16u}) {
        auto *ptr = pool.get(initial_ids[idx]);
        REQUIRE(ptr != nullptr);
        ptr->label = "mutated";
        ptr->values.push_back(999);
    }

    // Case D: destroy slots that were live in snapshot (bumping their generations).
    for (loia::usize idx : {2u, 10u, 18u}) {
        auto *ptr = pool.get(initial_ids[idx]);
        REQUIRE(ptr != nullptr);
        pool.destroy(ptr, initial_ids[idx].index());
    }

    // Case B: allocate new slots filling holes AND adding 2 extra chunks (chunks 3 & 4).
    loia::Vec<DomId> created_ids;
    for (int i = 0; i < 20; ++i) {
        loia::Vec<int> vals;
        vals.push_back(1000 + i);
        auto [id, ptr] = pool.emplace(&clear_calls, &child_deletes, loia::format("new_{}", i), loia::move(vals));
        REQUIRE(ptr != nullptr);
        created_ids.push_back(id);
    }
    CHECK(pool.chunk_count() >= 5u);

    const int child_deletes_before_restore = child_deletes;
    pool.restore_snapshot(loia::move(snap));

    // Zero child_deletes during rollback teardown; every destroyed/snapshot payload used clear_dom_links_for_rollback.
    CHECK(child_deletes == child_deletes_before_restore);
    CHECK(pool.chunk_count() == 3u);
    CHECK(pool.live_count() == 16u);

    // Verify Case A holes remain dead and Case C/D slots match exact original DomId, generation, and payload.
    for (loia::usize i = 0; i < initial_ids.size(); ++i) {
        const bool expected_dead = (i == 1 || i == 5 || i == 9 || i == 14);
        auto *ptr = pool.get(initial_ids[i]);
        if (expected_dead) {
            CHECK(ptr == nullptr, "slot {}", i);
        } else {
            REQUIRE(ptr != nullptr, "slot {}", i);
            CHECK(ptr->label == loia::format("item_{}", i));
            REQUIRE(ptr->values.size() == 2u);
            CHECK(ptr->values[0] == (static_cast<int>(i)));
            CHECK(ptr->values[1] == (static_cast<int>(i * 10)));
        }
    }

    // Subsequent allocations & full teardown must succeed cleanly under ASan.
    loia::Vec<DomId> post_ids;
    for (int i = 0; i < 12; ++i) {
        auto [id, ptr] = pool.emplace(&clear_calls, &child_deletes, "post", loia::Vec<int>{});
        REQUIRE(ptr != nullptr);
        post_ids.push_back(id);
    }
    loia::Vec<DomId> all_live;
    pool.for_each_live([&](DomId id, SnapshotPoolPayload &) { all_live.push_back(id); });
    for (DomId id : all_live) {
        pool.destroy(pool.get(id), id.index());
    }
    CHECK(pool.empty());
}

TEST("ScoreCheckpointTest/CompositeDomRollbackCommitDropAndSubsequentEdit") {
    auto doc = open_path(fixture_path("engrave/tests/data/write470/spanners.mscx"));
    REQUIRE(doc.has_value());
    MasterScore &master = master_of(**doc);
    master.ensure_layout();
    REQUIRE(master.sanity_check().has_value());

    const loia::String baseline_mscx = export_mscx_bytes(**doc);
    const loia::u64 baseline_live = master.dom_pool()->total_live();
    const loia::usize baseline_eids = master.eid_register()->size();
    const loia::u32 baseline_links = master.link_pool()->live_group_count();
    const loia::usize baseline_measures = master.nmeasures();

    Measure *first_m = master.first_measure();
    REQUIRE(first_m != nullptr);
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
    REQUIRE(target_chord != nullptr);
    REQUIRE(target_note != nullptr);
    const DomId chord_id = target_chord->dom_id();
    const DomId note_id = target_note->dom_id();
    const int orig_pitch = target_note->pitch();

    // 1. Commit-drop path: capture & drop without rolling back.
    {
        ScoreCheckpoint dropped = ScoreCheckpoint::capture(master);
        CHECK((static_cast<bool>(dropped)));
    }
    master.ensure_layout();
    REQUIRE(master.sanity_check().has_value());
    CHECK(master.dom_pool()->total_live() == baseline_live);
    CHECK(export_mscx_bytes(**doc) == baseline_mscx);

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
    CHECK(master.dom_pool()->total_live() != baseline_live);

    // Roll back while MutationSession is still active (simulating failed transaction).
    loia::move(cp).rollback(master);
    master.mutation_session()->end(true);

    // Verify exact pool, EID, LinkGroup, DomId, layout, sanity, and byte-identical MSCX invariants.
    CHECK(master.dom_pool()->total_live() == baseline_live);
    CHECK(master.eid_register()->size() == baseline_eids);
    CHECK(master.link_pool()->live_group_count() == baseline_links);
    CHECK(master.nmeasures() == baseline_measures);

    CHECK(master.dom_pool()->get_object(first_measure_id) == first_m);
    auto *restored_chord = master.dom_pool()->get_concrete<Chord>(chord_id);
    auto *restored_note = master.dom_pool()->get_concrete<Note>(note_id);
    REQUIRE(restored_chord != nullptr);
    REQUIRE(restored_note != nullptr);
    CHECK(restored_note->pitch() == orig_pitch);
    CHECK(restored_chord->tuplet() == nullptr);

    master.ensure_layout();
    REQUIRE(master.sanity_check().has_value());
    CHECK(export_mscx_bytes(**doc) == baseline_mscx);

    // 3. Subsequent committed edit after rollback must work cleanly.
    {
        Command cmd(master);
        restored_note->change_property(Pid::PITCH, orig_pitch + 2);
        cmd.commit();
    }
    master.ensure_layout();
    REQUIRE(master.sanity_check().has_value());
    CHECK(restored_note->pitch() == orig_pitch + 2);
    CHECK(export_mscx_bytes(**doc) != baseline_mscx);
}

TEST("ScoreCheckpointTest/NonTrivialSubObjectsRebindAndCommitDrop") {
    auto doc = open_path(fixture_path("engrave/tests/data/write470/ties.mscx"));
    REQUIRE(doc.has_value());
    MasterScore &master = master_of(**doc);
    master.ensure_layout();
    REQUIRE(master.sanity_check().has_value());

    Measure *m1 = master.first_measure();
    REQUIRE(m1 != nullptr);
    Segment *seg1 = m1->first(SegmentType::CHORD_REST);
    REQUIRE(seg1 != nullptr);
    Part *part = master.parts().front();
    Staff *staff = master.staff(0);
    REQUIRE(part != nullptr);
    REQUIRE(staff != nullptr);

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
    REQUIRE(existing_tie != nullptr);
    REQUIRE(tied_start != nullptr);
    REQUIRE(tied_end != nullptr);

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
        stc->attach_staff_type(*stored_st);
        m1->add(stc);

        harm = Factory::create_harmony(seg1);
        harm->set_track(0);
        harm->set_harmony("Cmaj7");
        seg1->add(harm);
        CHECK(!harm->get_realized_harmony().notes().empty());

        constexpr loia::StrView minimal_svg = "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"10\" height=\"10\"></svg>";
        img = Factory::create_image(m1);
        img->set_track(0);
        REQUIRE(img->load_from_data(
            "svg", loia::Span<const loia::u8>(reinterpret_cast<const loia::u8 *>(minimal_svg.data()), minimal_svg.size())));
        img_store_item = img->store_item();
        REQUIRE(img_store_item != nullptr);
        REQUIRE(img_store_item->is_used());
        m1->add(img);

        cmd.commit();
    }

    auto *jp = tied_start->tie_jump_points()->add(tied_end, true, 0, true);
    existing_tie->set_jump_point(jp);
    REQUIRE(tied_start->tie_jump_points()->find_jump_point("jumpPoint0") == jp);
    REQUIRE(existing_tie->jump_point() == jp);

    const DomId ic_id = ic->dom_id();
    const DomId stc_id = stc->dom_id();
    const DomId harm_id = harm->dom_id();
    const DomId img_id = img->dom_id();
    const DomId tie_id = existing_tie->dom_id();
    const DomId start_note_id = tied_start->dom_id();
    const loia::usize baseline_midi_size = master.midi_mapping().size();
    const loia::u64 baseline_live = master.dom_pool()->total_live();

    // Commit-drop test: must leave ImageStoreItem referenced and all sub-objects intact.
    {
        ScoreCheckpoint dropped = ScoreCheckpoint::capture(master);
        CHECK((static_cast<bool>(dropped)));
    }
    CHECK(img_store_item->is_used());
    CHECK(harm->realized_harmony().harmony() == harm);
    CHECK(stc->staff_type() == staff->staff_type(m1->tick()));
    REQUIRE(tied_start->tie_jump_points()->find_jump_point("jumpPoint0") != nullptr);
    CHECK(existing_tie->jump_point() == tied_start->tie_jump_points()->find_jump_point("jumpPoint0"));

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
        CHECK(existing_tie->jump_point() == nullptr);

        // Delete existing Image (drops ImageStoreItem refcount to 0) and create a new Image.
        m1->remove(img);
        delete img;
        CHECK(!img_store_item->is_used());

        constexpr loia::StrView extra_svg = "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"20\" height=\"20\"></svg>";
        Image *extra_img = Factory::create_image(m1);
        extra_img->set_track(0);
        REQUIRE(extra_img->load_from_data(
            "svg", loia::Span<const loia::u8>(reinterpret_cast<const loia::u8 *>(extra_svg.data()), extra_svg.size())));
        m1->add(extra_img);
    }

    // Roll back!
    loia::move(cp).rollback(master);
    master.mutation_session()->end(true);

    CHECK(master.dom_pool()->total_live() == baseline_live);

    // 1) Verify Part + InstrumentChange + MidiMapping rebinds.
    auto *r_ic = master.dom_pool()->get_concrete<InstrumentChange>(ic_id);
    REQUIRE(r_ic != nullptr);
    REQUIRE(r_ic->instrument() != nullptr);
    CHECK(r_ic->instrument()->track_name() == "Oboe");
    CHECK(part->instrument(seg1->tick()) == r_ic->instrument());
    CHECK(part->instrument()->track_name() != "MutatedPrimary");
    CHECK(master.midi_mapping().size() == baseline_midi_size);

    // 2) Verify Staff + StaffTypeChange rebind.
    auto *r_stc = master.dom_pool()->get_concrete<StaffTypeChange>(stc_id);
    REQUIRE(r_stc != nullptr);
    CHECK(!r_stc->owns_staff_type());
    CHECK(r_stc->staff_type() == staff->staff_type(m1->tick()));
    CHECK(r_stc->staff_type()->lines() == 6);

    // 3) Verify Harmony + RealizedHarmony rebind.
    auto *r_harm = master.dom_pool()->get_concrete<Harmony>(harm_id);
    REQUIRE(r_harm != nullptr);
    CHECK(r_harm->realized_harmony().harmony() == r_harm);
    CHECK(r_harm->harmony_name() == "Cmaj7");
    CHECK(!r_harm->get_realized_harmony().notes().empty());

    // 4) Verify Note::jump_points_ <-> Tie::jump_point_ rebind.
    auto *r_note = master.dom_pool()->get_concrete<Note>(start_note_id);
    auto *r_tie = master.dom_pool()->get_concrete<Tie>(tie_id);
    REQUIRE(r_note != nullptr);
    REQUIRE(r_tie != nullptr);
    TieJumpPoint *r_jp = r_note->tie_jump_points()->find_jump_point("jumpPoint0");
    REQUIRE(r_jp != nullptr);
    CHECK(r_tie->jump_point() == r_jp);
    CHECK(r_jp->jump_point_list() == r_note->tie_jump_points());
    CHECK(r_jp->jump_point_list()->note() == r_note);
    CHECK(r_jp->active());

    // 5) Verify Image + ImageStoreItem refcount restored.
    auto *r_img = master.dom_pool()->get_concrete<Image>(img_id);
    REQUIRE(r_img != nullptr);
    CHECK(r_img->store_item() == img_store_item);
    CHECK(img_store_item->is_used());

    master.ensure_layout();
    REQUIRE(master.sanity_check().has_value());
}

TEST("ScoreCheckpointTest/ExcerptAddRemoveAndAddThenRemoveRollback") {
    auto doc = open_path(fixture_path("engrave/tests/data/write470/excerpts.mscx"));
    REQUIRE(doc.has_value());
    MasterScore &master = master_of(**doc);
    master.ensure_layout();
    REQUIRE(!master.excerpts().empty());
    for (Excerpt *ex : master.excerpts()) {
        REQUIRE(ex != nullptr);
        REQUIRE(ex->excerpt_score() != nullptr);
        ex->excerpt_score()->ensure_layout();
    }
    REQUIRE(master.sanity_check().has_value());

    const loia::usize baseline_excerpt_count = master.excerpts().size();
    Excerpt *orig_ex0 = master.excerpts()[0];
    Score *orig_ex0_score = orig_ex0->excerpt_score();
    const loia::String orig_ex0_name = orig_ex0->name();
    const loia::u64 baseline_live = master.dom_pool()->total_live();
    const loia::u32 baseline_links = master.link_pool()->live_group_count();
    const loia::usize baseline_eids = master.eid_register()->size();
    const loia::String baseline_mscx = export_mscx_bytes(**doc);

    // Subcase A: Roll back ADDING a new excerpt (with its own LayoutDataStore!).
    {
        ScoreCheckpoint cp = ScoreCheckpoint::capture(master);
        master.mutation_session()->begin();
        auto owner = loia::make_box<Excerpt>(&master);
        auto *added = owner.get();
        added->set_name("TempRollbackPart");
        added->append_part(master.parts().front());
        master.init_and_add_excerpt(loia::move(owner));
        REQUIRE(master.excerpts().size() == baseline_excerpt_count + 1);
        added->excerpt_score()->ensure_layout();

        loia::move(cp).rollback(master);
        master.mutation_session()->end(true);
    }

    CHECK(master.excerpts().size() == baseline_excerpt_count);
    CHECK(master.excerpts()[0] == orig_ex0);
    CHECK(master.excerpts()[0]->excerpt_score() == orig_ex0_score);
    CHECK(master.dom_pool()->total_live() == baseline_live);
    CHECK(master.link_pool()->live_group_count() == baseline_links);
    CHECK(master.eid_register()->size() == baseline_eids);
    master.ensure_layout();
    orig_ex0_score->ensure_layout();
    REQUIRE(master.sanity_check().has_value());
    CHECK(export_mscx_bytes(**doc) == baseline_mscx);

    // Subcase B: Roll back REMOVING an existing excerpt (verifying exact Excerpt* & Score* address preservation).
    {
        ScoreCheckpoint cp = ScoreCheckpoint::capture(master);
        master.mutation_session()->begin();
        orig_ex0->set_name("MutatedBeforeRemove");
        mutate_remove_excerpt(orig_ex0);
        CHECK(master.excerpts().size() == baseline_excerpt_count - 1);

        loia::move(cp).rollback(master);
        master.mutation_session()->end(true);
    }

    REQUIRE(master.excerpts().size() == baseline_excerpt_count);
    CHECK(master.excerpts()[0] == orig_ex0);
    CHECK(master.excerpts()[0]->excerpt_score() == orig_ex0_score);
    CHECK(master.excerpts()[0]->name() == orig_ex0_name);
    CHECK(master.dom_pool()->total_live() == baseline_live);
    CHECK(master.link_pool()->live_group_count() == baseline_links);
    CHECK(master.eid_register()->size() == baseline_eids);
    master.ensure_layout();
    orig_ex0_score->ensure_layout();
    REQUIRE(master.sanity_check().has_value());
    CHECK(export_mscx_bytes(**doc) == baseline_mscx);

    // Subcase C: Add AND remove a brand-new excerpt in the same tx (sits in detached_roots), then roll back (0 leaks under ASan!).
    {
        ScoreCheckpoint cp = ScoreCheckpoint::capture(master);
        master.mutation_session()->begin();
        auto owner = loia::make_box<Excerpt>(&master);
        auto *ephemeral = owner.get();
        ephemeral->set_name("EphemeralPart");
        ephemeral->append_part(master.parts().front());
        master.init_and_add_excerpt(loia::move(owner));
        mutate_remove_excerpt(ephemeral);

        loia::move(cp).rollback(master);
        master.mutation_session()->end(true);
    }

    REQUIRE(master.excerpts().size() == baseline_excerpt_count);
    CHECK(master.dom_pool()->total_live() == baseline_live);
    CHECK(master.link_pool()->live_group_count() == baseline_links);
    master.ensure_layout();
    REQUIRE(master.sanity_check().has_value());
}

TEST("ScoreCheckpointTest/LargeMetaTagsCowCaptureMutationAndRollback") {
    auto doc = open_path(fixture_path("engrave/tests/data/write470/minimal.mscx"));
    REQUIRE(doc.has_value());
    MasterScore &master = master_of(**doc);

    constexpr loia::usize payload_bytes = 14u * 1024u * 1024u;
    master.meta_tags()["large metadata"] = loia::String::repeated('A', payload_bytes);
    const char *const orig_data_ptr = static_cast<const Score &>(master).meta_tags().at("large metadata").data();

    // Commit-drop: O(1) capture shares buffer without copying 14 MiB.
    {
        ScoreCheckpoint dropped = ScoreCheckpoint::capture(master);
        const auto &const_tags = static_cast<const Score &>(master).meta_tags();
        CHECK(const_tags.at("large metadata").data() == orig_data_ptr);
    }
    CHECK((static_cast<const Score &>(master).meta_tags().at("large metadata").data()) == orig_data_ptr);

    // Capture, mutate (triggers COW detach), then roll back (restores original shared buffer).
    ScoreCheckpoint cp = ScoreCheckpoint::capture(master);
    CHECK((static_cast<const Score &>(master).meta_tags().at("large metadata").data()) == orig_data_ptr);

    master.meta_tags()["large metadata"] = "short_replacement";
    CHECK((static_cast<const Score &>(master).meta_tags().at("large metadata")) == "short_replacement");
    CHECK((static_cast<const Score &>(master).meta_tags().at("large metadata").data()) != orig_data_ptr);

    loia::move(cp).rollback(master);
    const loia::String &restored = static_cast<const Score &>(master).meta_tags().at("large metadata");
    CHECK(restored.size() == payload_bytes);
    CHECK(restored.data() == orig_data_ptr);
    CHECK(restored[0] == 'A');
    CHECK(restored[payload_bytes - 1] == 'A');
}

TEST("ScoreCheckpointTest/AutomationDataCowMutationAndRollback") {
    auto doc = open_path(fixture_path("tests/data/inputs/golden/hairpins_and_repeats.mscx"));
    REQUIRE(doc.has_value());
    MasterScore &master = master_of(**doc);
    master.ensure_layout();

    // Trigger automation initialization via update_repeat_list / init_automation.
    master.init_automation();
    auto baseline_data = master.automation_data();
    REQUIRE(baseline_data.has_value());
    const AutomationData *const baseline_ptr = baseline_data->get();
    const AutomationCurveMap baseline_curves = baseline_ptr->curves();
    const BeatsPerSecond baseline_mult = master.runtime_tempo_state().multiplier;
    const double baseline_tempo_0 = master.tempo(Fraction(0, 1)).val;

    // Release our local Arc reference so master holds the sole ref before checkpoint capture.
    baseline_data.reset();

    ScoreCheckpoint cp = ScoreCheckpoint::capture(master);
    {
        auto shared_after_capture = master.automation_data();
        REQUIRE(shared_after_capture.has_value());
        CHECK(shared_after_capture->get() == baseline_ptr);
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
        REQUIRE(mutated_data.has_value());
        CHECK(mutated_data->get() != baseline_ptr);
        CHECK_NEAR(master.runtime_tempo_state().multiplier.val, 1.5, 1e-9);
    }

    loia::move(cp).rollback(master);

    auto restored_data = master.automation_data();
    REQUIRE(restored_data.has_value());
    CHECK(restored_data->get() == baseline_ptr);
    CHECK(restored_data->get()->curves().size() == baseline_curves.size());
    CHECK_NEAR(master.runtime_tempo_state().multiplier.val, baseline_mult.val, 1e-9);
    CHECK_NEAR(master.tempo(Fraction(0, 1)).val, baseline_tempo_0, 1e-9);
    CHECK(master.tempo_timeline_override() == nullptr);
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

loia::String native_source_bytes(engrave::Document &doc) {
    auto exported = engrave::runtime::export_native_score(
        engrave::DocAccess::context(doc), *engrave::DocAccess::master_score(doc), engrave::Format::MSCX,
        engrave::runtime::ScoreWriteOptions{.standalone_score = true, .transaction_snapshot = true});
    CHECK(exported, "{}", (exported ? "" : exported.error().message.c_str()));
    return exported ? loia::String(reinterpret_cast<const char *>(exported->data()), exported->size()) : loia::String{};
}

loia::String golden_path(loia::StrView name) {
    const loia::StrView wanted(name.data(), name.size());
    for (const auto &path : engrave::test::core_env().golden_corpus) {
        if (engrave::fs::filename(path) == wanted) return path;
    }
    return {};
}

loia::Optional<loia::Box<engrave::Document>> open_golden(loia::StrView name) {
    const loia::String path = golden_path(name);
    CHECK(!path.empty(), "missing golden fixture: {}", name);
    if (path.empty()) return loia::nullopt;
    auto opened = engrave::test::core_env().engine->open(path);
    CHECK(opened, "{}: {}", name, (opened ? "" : opened.error().message.c_str()));
    return opened ? loia::Optional<loia::Box<engrave::Document>>(loia::move(*opened)) : loia::nullopt;
}

struct OracleState {
    loia::String native_mscx;
    loia::Vec<loia::String> score_mscx;
    loia::Vec<loia::String> live_ids;
    loia::Vec<loia::String> eid_entries;
    loia::usize eid_size = 0;
    loia::u32 link_groups = 0;
    loia::u64 pool_live = 0;
    loia::Vec<loia::String> midi_mapping;
    loia::Vec<loia::String> sigmap;
    loia::Optional<AutomationCurveMap> automation;
    loia::String tempo_summary;
    loia::Vec<loia::String> styles;
    loia::Vec<loia::String> excerpts;
    loia::u64 revision = 0;
    loia::u64 source_revision = 0;
    loia::u64 saved_revision = 0;
    loia::usize layout_store_count = 0;
};

OracleState capture_oracle(engrave::Document &doc) {
    OracleState st;
    MasterScore &master = master_of(doc);
    st.native_mscx = native_source_bytes(doc);

    auto push_public_mscx = [&](engrave::ScoreSel sel) {
        auto bytes = doc.export_score({.format = engrave::Format::MSCX, .score = sel});
        CHECK(bytes, "{}", (bytes ? "" : bytes.error().message.c_str()));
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
        st.live_ids.push_back(loia::format("{} {} {}/{}/{}", engrave::to_string(entry.id), entry.object->type_name(), entry.placement.score,
                                           entry.placement.tick, entry.placement.track));
    }
    loia::sort(st.live_ids.begin(), st.live_ids.end());

    st.eid_size = master.eid_register()->size();
    for (const auto &[eid, obj] : master.eid_register()->entries()) {
        st.eid_entries.push_back(loia::format("{} {}", eid.to_string(), obj ? obj->type_name() : "null"));
    }
    loia::sort(st.eid_entries.begin(), st.eid_entries.end());

    st.link_groups = master.link_pool()->live_group_count();
    st.pool_live = master.dom_pool()->total_live();

    const auto &parts = master.parts();
    for (const MidiMapping &mm : master.midi_mapping()) {
        const auto it = loia::find(parts.begin(), parts.end(), mm.part());
        const auto part_idx = it == parts.end() ? -1 : static_cast<int>(it - parts.begin());
        st.midi_mapping.push_back(
            (loia::format("part={} port={} ch={} art={}", part_idx, int(mm.port()), int(mm.channel()), mm.articulation() != nullptr)));
    }

    if (const TimeSigMap *sm = master.sigmap()) {
        for (const auto &[tick, event] : *sm) {
            st.sigmap.push_back(loia::format("{}={}/{}({}/{})", tick, event.timesig().numerator(), event.timesig().denominator(),
                                             event.nominal().numerator(), event.nominal().denominator()));
        }
    }

    if (auto auto_data = master.automation_data(); auto_data.has_value()) {
        st.automation = (*auto_data)->curves();
    }

    const auto rt = master.runtime_tempo_state();
    const TempoTimeline &tl = master.tempo_timeline();
    st.tempo_summary = loia::format("mult={:.8f} t0={:.8f} u0={:.8f} u480={:.8f} u960={:.8f} u1920={:.8f} ov={}", rt.multiplier.val,
                                    master.tempo(Fraction(0, 1)).val, tl.utick2utime(0), tl.utick2utime(480), tl.utick2utime(960),
                                    tl.utick2utime(1920), master.tempo_timeline_override() != nullptr);

    for (const Score *sc : master.score_list()) {
        const MStyle &s = sc->style();
        st.styles.push_back(
            (loia::format("sp={:.6f} cp={} font={} sd={:.4f} pw={:.4f} mn={} ver={}/{}", s.spatium(), s.style_b(Sid::CONCERT_PITCH),
                          s.style_st(Sid::MUSICAL_SYMBOL_FONT), s.style_s(Sid::STAFF_DISTANCE).val(), s.style_d(Sid::PAGE_WIDTH),
                          s.style_b(Sid::SHOW_MEASURE_NUMBER), sc->mscore_version(), sc->mscore_revision())));
    }

    for (Excerpt *ex : master.excerpts()) {
        if (!ex) {
            st.excerpts.emplace_back("null");
            continue;
        }
        loia::String row = loia::format("name={} parts={} staves={}", ex->name(), ex->parts().size(),
                                        ex->excerpt_score() ? ex->excerpt_score()->nstaves() : 0);
        for (const auto &[src, dst] : ex->tracks_mapping()) {
            row += loia::format(" {}->{}", src, dst);
        }
        st.excerpts.push_back(loia::move(row));
    }

    st.revision = doc.revision();
    st.source_revision = master.source_revision();
    st.saved_revision = master.saved_revision();
    st.layout_store_count = engrave::DocAccess::impl(doc).layout_outputs.size();
    return st;
}

void expect_oracle_equal(const OracleState &before, const OracleState &after, loia::StrView label) {
    CHECK(after.revision == before.revision, "{}", label);
    CHECK(after.source_revision == before.source_revision, "{}", label);
    CHECK(after.saved_revision == before.saved_revision, "{}", label);
    CHECK(after.pool_live == before.pool_live, "{}", label);
    CHECK(after.eid_size == before.eid_size, "{}", label);
    CHECK(after.eid_entries == before.eid_entries, "{}", label);
    CHECK(after.live_ids == before.live_ids, "{}", label);
    CHECK(after.link_groups == before.link_groups, "{}", label);
    CHECK(after.midi_mapping == before.midi_mapping, "{}", label);
    CHECK(after.sigmap == before.sigmap, "{}", label);
    CHECK(after.automation == before.automation, "{}", label);
    CHECK(after.tempo_summary == before.tempo_summary, "{}", label);
    CHECK(after.styles == before.styles, "{}", label);
    CHECK(after.excerpts == before.excerpts, "{}", label);
    CHECK(after.layout_store_count == before.layout_store_count, "{}", label);
    CHECK(after.native_mscx == before.native_mscx, "{}", label);
    CHECK(after.score_mscx == before.score_mscx, "{}", label);
}

void verify_atomic_rollback(engrave::Document &doc, engrave::Batch batch, loia::StrView label, bool post_commit_reopen = false,
                            bool append_fail_op = true) {
    INFO("{}", loia::String(label));
    MasterScore &master = master_of(doc);
    for (Score *sc : master.score_list()) sc->ensure_layout();
    REQUIRE(master.sanity_check().has_value(), "{}", label);

    const OracleState before = capture_oracle(doc);
    if (append_fail_op) {
        batch.ops.push_back(runtime_fail_op(0));
    }
    const loia::usize expected_fail_idx = batch.ops.size() - 1;

    const auto res = doc.edit(batch, engrave::EditOptions{.expected_revision = before.revision});
    REQUIRE(res, "{}: {}", label, res.error().message.c_str());
    REQUIRE(res->rejection, "{}: expected rollback rejection", label);
    CHECK(res->rejection->op_index == expected_fail_idx, "{}", label);
    CHECK(!res->rejection->error.poisoned, "{}", label);
    CHECK(res->applied == 0u, "{}", label);
    CHECK(res->revision == before.revision, "{}", label);
    CHECK(res->created.empty(), "{}", label);
    CHECK(res->removed.empty(), "{}", label);
    CHECK(res->replaced.empty(), "{}", label);

    const OracleState after = capture_oracle(doc);
    expect_oracle_equal(before, after, label);

    for (Score *sc : master.score_list()) sc->ensure_layout();
    REQUIRE(master.sanity_check().has_value(), "{}", label);
    CHECK(native_source_bytes(doc) == before.native_mscx, "{}", label);

    if (post_commit_reopen) {
        const auto committed = doc.edit(make_batch(engrave::InsertMeasures{loia::nullopt, 1}), engrave::EditOptions{});
        REQUIRE(committed, "{} post-rollback commit: {}", label, committed.error().message.c_str());
        REQUIRE(!committed->rejection, "{} post-rollback commit rejected: {}", label, committed->rejection->error.message.c_str());
        CHECK(doc.revision() == before.revision + 1, "{}", label);
        for (Score *sc : master.score_list()) sc->ensure_layout();
        REQUIRE(master.sanity_check().has_value(), "{}", label);

        const auto saved = doc.export_score({.format = engrave::Format::MSCZ});
        REQUIRE(saved, "{} MSCZ export: {}", label, saved.error().message.c_str());
        auto reopened = engrave::test::core_env().engine->open(saved->as_span());
        REQUIRE(reopened, "{} MSCZ reopen: {}", label, reopened.error().message.c_str());
        for (Score *sc : master_of(**reopened).score_list()) sc->ensure_layout();
        REQUIRE(master_of(**reopened).sanity_check().has_value(), "{}", label);
    }
}

engrave::ElementId first_measure_id(engrave::Document &doc, int index = 0) {
    Measure *m = master_of(doc).first_measure();
    for (int i = 0; i < index && m; ++i) m = m->next_measure();
    CHECK(m != nullptr);
    return m ? engrave::from_engine(m->eid()) : engrave::ElementId{};
}

loia::Pair<engrave::ElementId, engrave::ElementId> find_neighbour_crs(engrave::Document &doc) {
    MasterScore &master = master_of(doc);
    loia::Vec<ChordRest *> crs;
    for (Measure *m = master.first_measure(); m; m = m->next_measure()) {
        for (Segment *s = m->first(SegmentType::CHORD_REST); s; s = s->next(SegmentType::CHORD_REST)) {
            if (EngravingItem *el = s->element(0); el && el->is_chord_rest() && el->eid().is_valid()) {
                crs.push_back(to_chord_rest(el));
            }
        }
    }
    for (loia::usize i = 1; i < crs.size(); ++i) {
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

TEST("EditJournal/EveryPrefixMatchesCheckpointAcrossFourExcerpts") {
    auto made = engrave::test::core_env().engine->create_document(
        {.title = "Before", .parts = loia::Vec<loia::String>::of("violin", "violin", "viola", "violoncello"), .measures = 3});
    REQUIRE(made, "{}", made.error().message.c_str());
    auto &doc = **made;
    auto &master = master_of(doc);
    const engrave::RelativePosition start{{0}, 0, 0, {0, 1}};
    const engrave::RelativePosition end{{0}, 0, 0, {1, 4}};
    engrave::Batch setup;
    loia::Vec<engrave::Ref> parts;
    for (int i = 0; i < 4; ++i) {
        auto position = start;
        position.staff = i;
        setup.ops.push_back(engrave::EnterNotes{position, {1, 4}, make_pitches(60)});
        position.offset = {1, 4};
        setup.ops.push_back(engrave::EnterNotes{position, {1, 4}, make_pitches(62)});
        parts.push_back(engrave::PartIndex{i});
    }
    setup.ops.push_back(engrave::GenerateExcerpts{loia::move(parts)});
    auto result = doc.edit(setup);
    REQUIRE((result && !result->rejection));
    REQUIRE(master.excerpts().size() == 4u);
    engrave::Batch batch;
    for (int i = 0; i < 4; ++i) {
        auto *chord = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(staff2track(i)));
        REQUIRE(chord);
        auto *note = chord->notes().front();
        REQUIRE(note->has_links());
        const auto id = engrave::from_engine(note->eid());
        batch.ops.push_back(engrave::SetPitch{id, 61, 21});
        batch.ops.push_back(engrave::SetPitch{id, 64, 18});
    }
    const auto note_id = engrave::harness::find_id(doc, "Note");
    batch.ops.push_back(engrave::AddMark{.mark = {.body = engrave::DynamicMark{"mf"}}, .start = engrave::Ref{start}});
    batch.ops.push_back(engrave::SetProperty{engrave::OpRef{batch.ops.size() - 1, 0}, "color", engrave::Color{32, 20, 55}});
    batch.ops.push_back(engrave::AddSpanner{"Slur", start, end});
    batch.ops.push_back(engrave::AddSpannerToBarEnd{"HairPin", start, {engrave::MeasureIndex{0}}});
    batch.ops.push_back(engrave::SetStyle{loia::nullopt, "pageWidth", 9.5});
    batch.ops.push_back(engrave::SetProperty{note_id, "color", engrave::Color{80, 0, 0}});
    batch.ops.push_back(engrave::ResetProperty{note_id, "color"});
    batch.ops.push_back(engrave::SetScoreInfo{.title = "After"});
    const auto chord_id = engrave::harness::find_id(doc, "Chord");
    batch.ops.push_back(engrave::SetProperty{engrave::AuthoredTargetRef{chord_id, "stem"}, "color", engrave::Color{20, 0, 20}});
    batch.ops.push_back(engrave::AddMark{.mark = {.body = engrave::ArticulationMark{"staccato"}}, .start = engrave::Ref{start}});
    batch.ops.push_back(engrave::AddMark{.mark = {.body = engrave::ArticulationMark{"mordent", true}}, .start = engrave::Ref{end}});
    batch.ops.push_back(engrave::AddMark{.mark = {.body = engrave::LyricMark{.text = "ah"}}, .start = engrave::Ref{start}});
    const auto warm = doc.edit(make_batch(engrave::SetPitch{note_id, 60, 14}));
    REQUIRE((warm && !warm->rejection));
    for (auto *score : master.score_list()) score->ensure_layout();
    const auto before = capture_oracle(doc);
    const auto dump = [&] { return engrave::runtime::dump_json(engrave::runtime::semantic_dump(&master), 1); };
    const auto semantic = dump();
    const auto render = doc.render({.format = engrave::RenderFormat::SVG});
    REQUIRE(render);
    const auto epoch = master.document_epoch;
    const auto style_revision = master.style().revision();
    const auto registry_revision = master.eid_register()->revision();
    const auto rows = master.rhythm_baseline.nonempty.size();
    REQUIRE(master.rhythm_baseline.document_epoch == epoch);
    engrave::Batch prefix;
    for (const auto &op : batch.ops) {
        prefix.ops.push_back(op);
        auto rejected = prefix;
        rejected.ops.push_back(runtime_fail_op());
        REQUIRE(engrave::api::can_use_edit_journal(master, rejected));
        auto failed = doc.edit(rejected);
        REQUIRE((failed && failed->rejection));
        CHECK(failed->rejection->op_index == prefix.ops.size());
        CHECK(failed->applied == 0u);
        CHECK(master.document_epoch == epoch);
        CHECK(master.rhythm_baseline.document_epoch == epoch);
        CHECK(master.rhythm_baseline.nonempty.size() == rows);
        CHECK(master.style().revision() == style_revision);
        CHECK(master.eid_register()->revision() == registry_revision);
        CHECK(!master.mutation_session()->detached().has_sources());
        for (auto *score : master.score_list()) CHECK(score->spanner_map().find_overlapping(0, 1920).empty());
        CHECK(dump() == semantic);
        expect_oracle_equal(before, capture_oracle(doc), "journal");
        auto again = doc.render({.format = engrave::RenderFormat::SVG});
        REQUIRE(again);
        CHECK(again->pages == render->pages);
    }

    // The same prefixes actually publish their writes on the checkpoint path.
    master.normalize_tracking.force_full = true;
    prefix.ops.clear();
    for (const auto &op : batch.ops) {
        prefix.ops.push_back(op);
        auto rejected = prefix;
        rejected.ops.push_back(runtime_fail_op());
        REQUIRE(!engrave::api::can_use_edit_journal(master, rejected));
        auto failed = doc.edit(rejected);
        REQUIRE((failed && failed->rejection));
        CHECK(failed->rejection->op_index == prefix.ops.size());
        expect_oracle_equal(before, capture_oracle(doc), "checkpoint");
        CHECK(dump() == semantic);
    }
    master.normalize_tracking.force_full = false;
    const auto subsequent = doc.edit(make_batch(engrave::SetPitch{note_id, 61, 21}));
    REQUIRE((subsequent && !subsequent->rejection));
    CHECK(master.rhythm_baseline.document_epoch == master.document_epoch);
    REQUIRE(doc.render({.format = engrave::RenderFormat::SVG}));
    REQUIRE(master.sanity_check().has_value());
    REQUIRE(engrave::api::can_use_edit_journal(master, batch));
    const auto accepted = doc.edit(batch);
    REQUIRE((accepted && !accepted->rejection));
    CHECK(accepted->applied == batch.ops.size());
    CHECK(master.rhythm_baseline.document_epoch == master.document_epoch);
    for (auto *score : master.score_list()) {
        auto *chord = to_chord(score->first_measure()->first(SegmentType::CHORD_REST)->element(0));
        REQUIRE(chord);
        CHECK(chord->notes().front()->pitch() == 64);
        score->ensure_layout();
    }
    CHECK(master.spanner_map().find_overlapping(0, 1920).size() == 2u);
    REQUIRE(doc.render({.format = engrave::RenderFormat::SVG}));
    REQUIRE(master.sanity_check().has_value());
    const auto mixed = make_batch(engrave::InsertMeasures{loia::nullopt, 1}, engrave::SetPitch{note_id, 63, 11});
    CHECK(!engrave::api::can_use_edit_journal(master, mixed));
    verify_atomic_rollback(doc, mixed, "structural fallback");
}

TEST("EditJournal/BreakLyricsAndTempoMatchCheckpointWithLinkedParts") {
    auto made = engrave::test::core_env().engine->create_document({.parts = loia::Vec<loia::String>::of("violin", "viola"), .measures = 3});
    REQUIRE(made);
    auto &doc = **made;
    auto &master = master_of(doc);
    const engrave::RelativePosition start{{0}, 0, 0, {0, 1}};
    const engrave::RelativePosition next{{0}, 0, 0, {1, 4}};
    const auto setup =
        doc.edit(make_batch(engrave::EnterNotes{start, {1, 4}, make_pitches(60)}, engrave::EnterNotes{next, {1, 4}, make_pitches(62)},
                            engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::PartIndex{0}, engrave::PartIndex{1})}));
    REQUIRE((setup && !setup->rejection));
    REQUIRE(master.excerpts().size() == 2u);
    const auto note = engrave::harness::find_id(doc, "Note");
    const auto warm = doc.edit(make_batch(engrave::SetPitch{note, 61, 21}));
    REQUIRE((warm && !warm->rejection));
    for (auto *score : master.score_list()) score->ensure_layout();
    const auto before = capture_oracle(doc);
    const auto batch = make_batch(engrave::SetLayoutBreak{engrave::MeasureIndex{0}, "line", true}, engrave::AddLyrics{start, 0, "hel-lo"},
                                  engrave::SetTempo{.at = start, .bpm = 90.0});
    engrave::Batch prefix;
    for (const auto &op : batch.ops) {
        prefix.ops.push_back(op);
        auto reject = prefix;
        reject.ops.push_back(runtime_fail_op());
        REQUIRE(engrave::api::can_use_edit_journal(master, reject), "journal prefix {}", prefix.ops.size());
        const auto registry_revision = master.eid_register()->revision();
        verify_atomic_rollback(doc, reject, "journal", false, false);
        CHECK(master.eid_register()->revision() == registry_revision);
        master.normalize_tracking.force_full = true;
        REQUIRE(!engrave::api::can_use_edit_journal(master, reject));
        verify_atomic_rollback(doc, reject, "forced checkpoint", false, false);
        master.normalize_tracking.force_full = false;
        expect_oracle_equal(before, capture_oracle(doc), "linked parts");
        // Checkpoint restoration intentionally marks the whole score dirty.
        normalize_document(master);
    }
    CHECK(!engrave::api::can_use_edit_journal(master, make_batch(engrave::SetLayoutBreak{engrave::MeasureIndex{0}, "section", true})));
    CHECK(!engrave::api::can_use_edit_journal(master,
                                              make_batch(engrave::AddLyrics{start, 0, "hel-lo"}, engrave::AddLyrics{start, 0, "again"})));
    CHECK(!engrave::api::can_use_edit_journal(
        master,
        make_batch(engrave::AddLyrics{start, 0, "hel-lo"}, engrave::SetProperty{engrave::OpRef{0, 1}, "color", engrave::Color{1, 2, 3}})));
    REQUIRE(engrave::api::can_use_edit_journal(master, batch));
    const auto accepted = doc.edit(batch);
    REQUIRE((accepted && !accepted->rejection));
    REQUIRE(accepted->ops.size() == 3u);
    CHECK(accepted->ops[1].created.size() == 2u);
    CHECK(accepted->ops[2].created.size() == 1u);
    CHECK(master.first_measure()->line_break());
    CHECK(master.rhythm_baseline.document_epoch == master.document_epoch);
    CHECK_NEAR(master.tempo_timeline(false).tempo(0).val, 1.5, 1e-9);
    int lyric_scores = 0;
    for (auto *score : master.score_list()) {
        auto *segment = score->first_measure()->first(SegmentType::CHORD_REST);
        REQUIRE(segment);
        REQUIRE(segment->element(0));
        const auto &annotations = segment->annotations();
        CHECK(loia::any_of(annotations.begin(), annotations.end(), [](const auto *item) { return item->is_tempo_text(); }));
        if (score != &master) CHECK(!score->first_measure()->line_break());
        if (segment->element(0)->is_chord()) {
            ++lyric_scores;
            CHECK(to_chord(segment->element(0))->lyrics().size() == 1u);
            auto *second = segment->next1(SegmentType::CHORD_REST);
            REQUIRE((second && second->element(0) && second->element(0)->is_chord()));
            CHECK(to_chord(second->element(0))->lyrics().size() == 1u);
        }
        score->ensure_layout();
    }
    CHECK(lyric_scores == 2);
    REQUIRE(master.sanity_check().has_value());
    verify_atomic_rollback(doc, make_batch(engrave::SetLayoutBreak{engrave::MeasureIndex{0}, "page", true}), "break conflict");
}

TEST("ScoreCheckpointTest/ExhaustiveAllApiOpsAtomicRollbackOracle") {
    using Prop = loia::Pair<loia::String, engrave::Value>;
    using Props = loia::Vec<Prop>;
    loia::FlatSet<loia::String> covered_ops;

    auto cover = [&](loia::String op_name, engrave::Document &doc, engrave::Batch batch, bool post_commit = false) {
        covered_ops.insert(op_name);
        verify_atomic_rollback(doc, loia::move(batch), op_name, post_commit);
    };

    // --- MeasureOps (8) ---
    {
        auto doc = open_golden("linked_parts.mscx");
        REQUIRE(doc);
        cover("InsertMeasures", **doc, make_batch(engrave::InsertMeasures{first_measure_id(**doc, 0), 2}));
        cover("InsertMeasures(VBox)", **doc, make_batch(engrave::InsertMeasures{loia::nullopt, 1, "VBox"}));
        cover("RemoveMeasures", **doc, make_batch(engrave::RemoveMeasures{first_measure_id(**doc, 1), first_measure_id(**doc, 1)}), true);
    }
    {
        auto doc = open_golden("hairpins_and_repeats.mscx");
        REQUIRE(doc);
        cover("SetTimeSig", **doc, make_batch(engrave::SetTimeSig{first_measure_id(**doc, 1), {3, 4}}), true);
    }
    {
        auto doc = open_golden("linked_parts.mscx");
        REQUIRE(doc);
        cover("SetPickup", **doc, make_batch(engrave::InsertMeasures{first_measure_id(**doc, 0), 1}, engrave::SetPickup{{1, 4}}), true);
        cover("SetKeySig", **doc, make_batch(engrave::SetKeySig{first_measure_id(**doc, 0), 3, loia::nullopt}));
    }
    {
        auto doc = open_golden("custom_part_name.mscx");
        REQUIRE(doc);
        cover("InsertClef", **doc, make_batch(engrave::InsertClef{engrave::RelativePosition{engrave::MeasureIndex{1}, 0, 0, {0, 1}}, "F"}));
        cover("SetRepeatBarlines", **doc, make_batch(engrave::SetRepeatBarlines{first_measure_id(**doc, 1), true, true, 3}), true);
    }
    {
        auto doc = open_golden("repeat_with_2_voltas.mscx");
        REQUIRE(doc);
        cover("SetLayoutBreak", **doc, make_batch(engrave::SetLayoutBreak{first_measure_id(**doc, 1), "section", true}));
    }

    // --- NoteOps (6) ---
    {
        auto doc = open_golden("chordline_path.mscx");
        REQUIRE(doc);
        const auto chord_id = engrave::harness::find_id(**doc, "Chord");
        cover("EnterNotes", **doc,
              make_batch(engrave::EnterNotes{engrave::RelativePosition{engrave::MeasureIndex{0}, 0, 0, {3, 4}}, {1, 2}, make_pitches(65)}));
        cover("AddGraceChord", **doc,
              make_batch(engrave::AddGraceChord{chord_id, engrave::GraceEntry{engrave::GraceKind::Appoggiatura, {1, 8}, make_pitches(74)}}),
              true);
    }
    {
        auto made = engrave::test::core_env().engine->create_document({.template_id = "Treble_Clef"});
        REQUIRE(made, "{}", made.error().message.c_str());
        REQUIRE((*made)->edit(make_batch(engrave::AddPart{"drumset"})));
        cover("EnterDrums", **made,
              make_batch(engrave::EnterDrums{engrave::RelativePosition{engrave::MeasureIndex{0}, 1, 0, {0, 1}},
                                             {1, 4},
                                             loia::Vec<engrave::DrumKey>::of(engrave::DrumKey{36}, engrave::DrumKey{42})}),
              true);
    }
    {
        auto doc = open_golden("linked_parts.mscx");
        REQUIRE(doc);
        const auto note_id = engrave::harness::find_id(**doc, "Note");
        cover("SetPitch", **doc, make_batch(engrave::SetPitch{note_id, 73, 21}));
    }
    {
        auto doc = open_golden("hairpins_and_repeats.mscx");
        REQUIRE(doc);
        const auto chord_id = engrave::harness::find_id(**doc, "Chord");
        cover("SetDuration", **doc, make_batch(engrave::SetDuration{chord_id, {1, 2}}), true);
    }
    {
        auto doc = open_golden("layout_elements.mscx");
        REQUIRE(doc);
        const auto chord_id = engrave::harness::find_id(**doc, "Chord");
        cover("Remove", **doc, make_batch(engrave::Remove{chord_id}), true);
    }

    // --- PartOps (5) ---
    {
        auto doc = open_golden("linked_parts.mscx");
        REQUIRE(doc);
        const auto part0 = engrave::from_engine(master_of(**doc).parts().front()->eid());
        const auto staff1 = engrave::from_engine(master_of(**doc).staff(1)->eid());
        cover("AddPart", **doc, make_batch(engrave::AddPart{"piano", engrave::Ref{part0}}));
        cover("RemoveStaff", **doc, make_batch(engrave::RemoveStaff{staff1}), true);
    }
    {
        auto doc = open_golden("chordline_path.mscx");
        REQUIRE(doc);
        const auto part1 = engrave::from_engine(master_of(**doc).parts()[1]->eid());
        cover("RemovePart", **doc, make_batch(engrave::RemovePart{part1}), true);
    }
    {
        auto doc = open_golden("hairpins_and_repeats.mscx");
        REQUIRE(doc);
        const auto part0 = engrave::from_engine(master_of(**doc).parts().front()->eid());
        cover("AddStaff", **doc, make_batch(engrave::AddStaff{part0}), true);
    }
    {
        auto doc = open_golden("custom_part_name.mscx");
        REQUIRE(doc);
        const auto part0 = engrave::from_engine(master_of(**doc).parts().front()->eid());
        cover("GenerateExcerpts", **doc, make_batch(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::Ref{part0})}), true);
    }

    // --- PropertyOps (3) ---
    {
        auto doc = open_golden("linked_parts.mscx");
        REQUIRE(doc);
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
        REQUIRE(doc);
        const auto dyn_id = engrave::harness::find_id(**doc, "Dynamic");
        REQUIRE((*doc)->edit(make_batch(engrave::SetProperty{dyn_id, "visible", false})));
        cover("ResetProperty", **doc, make_batch(engrave::ResetProperty{dyn_id, "visible"}));
    }

    // --- SpannerOps (5) ---
    {
        auto doc = open_golden("hairpins_and_repeats.mscx");
        REQUIRE(doc);
        const auto [cr0, cr1] = find_neighbour_crs(**doc);
        const auto tie_note = find_tiable_note_id(**doc);
        REQUIRE(tie_note != (engrave::ElementId{}));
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
        REQUIRE(doc);
        cover("AddVolta", **doc,
              make_batch(engrave::AddVolta{first_measure_id(**doc, 1), first_measure_id(**doc, 1), loia::Vec<loia::i32>::of(1), true}),
              true);
    }
    {
        auto doc = open_golden("chordline_path.mscx");
        REQUIRE(doc);
        const auto chord_id = engrave::harness::find_id(**doc, "Chord");
        cover("AddTuplet", **doc, make_batch(engrave::AddTuplet{chord_id, chord_id, 3, 2}), true);
    }

    // --- TextOps (2) ---
    {
        auto doc = open_golden("linked_parts.mscx");
        REQUIRE(doc);
        const engrave::RelativePosition beat0{engrave::MeasureIndex{0}, 0, 0, {0, 1}};
        cover("AddText", **doc,
              make_batch(engrave::AddText{beat0, "staff", "dolce"}, engrave::AddText{beat0, "system", "Section A"},
                         engrave::AddText{beat0, "tempo", "Allegro"}, engrave::AddText{beat0, "lyrics_odd", "la"}));
    }
    {
        auto doc = open_golden("hairpins_and_repeats.mscx");
        REQUIRE(doc);
        const engrave::RelativePosition beat0{engrave::MeasureIndex{0}, 0, 0, {0, 1}};
        const auto chord_id = engrave::harness::find_id(**doc, "Chord");
        cover("Add", **doc,
              make_batch(engrave::Add{chord_id, "Articulation", Props::of(Prop{"symbol", engrave::Enum{"articAccentAbove"}})},
                         engrave::Add{beat0, "Fermata", Props::of(Prop{"symbol", engrave::Enum{"fermataAbove"}})},
                         engrave::Add{beat0, "Dynamic", Props::of(Prop{"text", loia::String("ff")})},
                         engrave::Add{beat0, "Harmony", Props::of(Prop{"text", loia::String("Cmaj7")})}),
              true);
    }

    // Verify the distinct API op names swept (InsertMeasures(VBox) is a bonus subcase, so erase it before counting).
    covered_ops.erase("InsertMeasures(VBox)");
    CHECK(covered_ops.size() == 29u);
}

TEST("ScoreCheckpointTest/AllRegisteredHarnessCasesAtomicRollback") {
    const auto &cases = engrave::harness::registered_cases();
    REQUIRE(!cases.empty());
    for (const auto &op_case : cases) {
        auto doc = open_golden(op_case.fixture);
        REQUIRE(doc, "{}", op_case.name);
        engrave::Batch batch = op_case.make(**doc);
        verify_atomic_rollback(**doc, loia::move(batch), op_case.name, false);
    }
}

TEST("ScoreCheckpointTest/ComplexMultiOpStaveSharingBendsExcerptsAndMidBatchException") {
    using Prop = loia::Pair<loia::String, engrave::Value>;
    using Props = loia::Vec<Prop>;

    // A. Complex chained multi-op batch with OpRef chaining, style changes, excerpts, tuplets, spanners, and 14 MiB meta_tags_ COW.
    {
        auto doc = open_golden("hairpins_and_repeats.mscx");
        REQUIRE(doc);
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
        const loia::u64 baseline_live = master.dom_pool()->total_live();
        const loia::u32 baseline_links = master.link_pool()->live_group_count();
        const loia::usize baseline_eids = master.eid_register()->size();
        const loia::usize baseline_excerpts = master.excerpts().size();
        const loia::usize baseline_measures = master.nmeasures();
        const loia::u64 baseline_rev = (*doc)->revision();

        batch.ops.push_back(runtime_fail_op(0));
        const auto res = (*doc)->edit(batch, engrave::EditOptions{.expected_revision = baseline_rev});
        REQUIRE(res, "{}", res.error().message.c_str());
        REQUIRE(res->rejection);
        CHECK(res->rejection->op_index == batch.ops.size() - 1);
        CHECK(!res->rejection->error.poisoned);
        CHECK((*doc)->revision() == baseline_rev);
        CHECK(master.dom_pool()->total_live() == baseline_live);
        CHECK(master.link_pool()->live_group_count() == baseline_links);
        CHECK(master.eid_register()->size() == baseline_eids);
        CHECK(master.excerpts().size() == baseline_excerpts);
        CHECK(master.nmeasures() == baseline_measures);
        CHECK((static_cast<const Score &>(master).meta_tags().at("large metadata").data()) == orig_meta_ptr);

        master.meta_tags().erase("large metadata");
        batch.ops.pop_back();
        verify_atomic_rollback(**doc, loia::move(batch), "ComplexMultiOpChained", true);
    }

    // B. Excerpts: remove existing excerpt (via RemovePart on its master part) + mutate + add new excerpt in one failing batch.
    {
        auto doc = open_path(fixture_path("engrave/tests/data/write470/excerpts.mscx"));
        REQUIRE(doc);
        MasterScore &master = master_of(**doc);
        if (master.parts().size() < 2) {
            REQUIRE((*doc)->edit(make_batch(engrave::AddPart{"violin", loia::nullopt})));
        }
        REQUIRE(master.parts().size() >= 2u);
        REQUIRE(!master.excerpts().empty());
        Excerpt *orig_ex0 = master.excerpts().front();
        Score *orig_ex0_score = orig_ex0->excerpt_score();
        const auto master_part0 = engrave::from_engine(master.parts().front()->eid());
        const auto master_part1 = engrave::from_engine(master.parts()[1]->eid());
        const auto master_note = engrave::harness::find_id(**doc, "Note");

        engrave::Batch batch =
            make_batch(engrave::SetProperty{master_note, "color", engrave::Color{10, 20, 30}}, engrave::RemovePart{master_part0},
                       engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::Ref{master_part1})});
        verify_atomic_rollback(**doc, loia::move(batch), "ExcerptsRemoveAddMutate", true);
        CHECK(master.excerpts().front() == orig_ex0);
        CHECK(master.excerpts().front()->excerpt_score() == orig_ex0_score);
    }

    // C. Stave sharing fixture rollback.
    {
        auto doc = open_path(fixture_path("engrave/tests/data/write470/shared_parts.source.mscx"));
        REQUIRE(doc);
        const auto note_id = engrave::harness::find_id(**doc, "Note");
        engrave::Batch batch =
            make_batch(engrave::InsertMeasures{first_measure_id(**doc, 0), 1}, engrave::SetPitch{note_id, 65},
                       engrave::SetProperty{note_id, "color", engrave::Color{255, 0, 0}}, engrave::SetStyle{loia::nullopt, "spatium", 2.0});
        verify_atomic_rollback(**doc, loia::move(batch), "StaveSharingRollback", true);
    }

    // D. Guitar bends / tab / grace prebend fixture rollback.
    {
        auto doc = open_golden("tab_grace_prebend.mscx");
        REQUIRE(doc);
        const auto note_id = engrave::harness::find_id(**doc, "Note");
        const auto chord_id = engrave::harness::find_id(**doc, "Chord");
        engrave::Batch batch = make_batch(engrave::InsertMeasures{first_measure_id(**doc, 0), 1},
                                          engrave::SetProperty{note_id, "color", engrave::Color{0, 128, 255}},
                                          engrave::SetStyle{loia::nullopt, "staffDistance", 11.0}, engrave::Remove{chord_id});
        verify_atomic_rollback(**doc, loia::move(batch), "TabGracePrebendRollback", true);
    }

    // E. Mid-batch engine failure (SetTimeSig non-representable 1/5 fails mid-rewrite).
    {
        auto doc = open_golden("hairpins_and_repeats.mscx");
        REQUIRE(doc);
        const auto note_id = engrave::harness::find_id(**doc, "Note");
        const auto m1 = first_measure_id(**doc, 1);
        engrave::Batch batch =
            make_batch(engrave::InsertMeasures{loia::nullopt, 2}, engrave::SetProperty{note_id, "color", engrave::Color{255, 0, 0}},
                       engrave::SetTimeSig{m1, {1, 5}});
        verify_atomic_rollback(**doc, loia::move(batch), "MidBatchStdRuntimeError", true, false);
    }
}

TEST("ScoreCheckpointTest/AtomicRollbackMatchesNamedCheckpointParity") {
    using Prop = loia::Pair<loia::String, engrave::Value>;
    using Props = loia::Vec<Prop>;

    auto seed = open_golden("linked_parts.mscx");
    REQUIRE(seed);
    const auto mscz = (*seed)->export_score({.format = engrave::Format::MSCZ});
    REQUIRE(mscz);
    auto doc_cp = engrave::test::core_env().engine->open(mscz->as_span());
    auto doc_named = engrave::test::core_env().engine->open(mscz->as_span());
    REQUIRE((doc_cp && doc_named));

    const auto make_multi_op = [](engrave::Document &doc) {
        const auto note_id = engrave::harness::find_id(doc, "Note");
        const auto chord_id = engrave::harness::find_id(doc, "Chord");
        const auto ex0 = engrave::from_engine(master_of(doc).excerpts().front()->excerpt_score()->eid());
        const engrave::RelativePosition beat0{engrave::MeasureIndex{0}, 0, 0, {0, 1}};
        return make_batch(engrave::SetProperty{note_id, "color", engrave::Color{255, 0, 0}},
                          engrave::SetStyle{loia::nullopt, "spatium", 2.2}, engrave::SetStyle{engrave::ScoreSel{ex0}, "pageWidth", 9.0},
                          engrave::AddText{beat0, "staff", "dolce"},
                          engrave::Add{chord_id, "Articulation", Props::of(Prop{"symbol", engrave::Enum{"articAccentAbove"}})},
                          engrave::Add{beat0, "Harmony", Props::of(Prop{"text", loia::String("G7")})},
                          engrave::AddPart{"flute", loia::nullopt}, engrave::InsertMeasures{loia::nullopt, 1});
    };

    const OracleState baseline = capture_oracle(**doc_cp);
    const loia::String baseline_sem = engrave::runtime::dump_json(engrave::runtime::semantic_dump(&master_of(**doc_cp)), 1);
    REQUIRE(native_source_bytes(**doc_named) == baseline.native_mscx);

    engrave::Batch cp_batch = make_multi_op(**doc_cp);
    cp_batch.ops.push_back(runtime_fail_op(0));
    const auto cp_res = (*doc_cp)->edit(cp_batch, engrave::EditOptions{});
    REQUIRE(cp_res, "{}", cp_res.error().message.c_str());
    REQUIRE(cp_res->rejection);
    CHECK(cp_res->rejection->op_index == cp_batch.ops.size() - 1);

    const OracleState after_cp = capture_oracle(**doc_cp);
    const loia::String cp_sem = engrave::runtime::dump_json(engrave::runtime::semantic_dump(&master_of(**doc_cp)), 1);
    expect_oracle_equal(baseline, after_cp, "AtomicMultiOp");
    CHECK(cp_sem == baseline_sem);
    REQUIRE(master_of(**doc_cp).sanity_check().has_value());

    REQUIRE((*doc_named)->checkpoint("pre"));
    const auto committed = (*doc_named)->edit(make_multi_op(**doc_named), engrave::EditOptions{.mode = engrave::EditMode::Prefix});
    REQUIRE(committed, "{}", committed.error().message.c_str());
    REQUIRE(!committed->rejection, "{}", committed->rejection->error.message.c_str());
    REQUIRE(native_source_bytes(**doc_named) != baseline.native_mscx);
    REQUIRE((*doc_named)->restore_checkpoint("pre"));

    const OracleState after_named = capture_oracle(**doc_named);
    const loia::String named_sem = engrave::runtime::dump_json(engrave::runtime::semantic_dump(&master_of(**doc_named)), 1);
    CHECK(after_cp.native_mscx == after_named.native_mscx);
    CHECK(after_cp.score_mscx == after_named.score_mscx);
    CHECK(cp_sem == named_sem);
    CHECK(after_cp.live_ids == after_named.live_ids);
    CHECK(after_cp.midi_mapping == after_named.midi_mapping);
    CHECK(after_cp.sigmap == after_named.sigmap);
    CHECK(after_cp.automation == after_named.automation);
    CHECK(after_cp.tempo_summary == after_named.tempo_summary);
    CHECK(after_cp.styles == after_named.styles);
    CHECK(after_cp.excerpts == after_named.excerpts);
}

TEST("ScoreCheckpointTest/PoolSnapshotMonotonicGenerationAndExceptionSafety") {
    // 1. Generations for dead slots (Case A, Case B) and popped extra chunks must never regress on rollback.
    {
        int clear_calls = 0;
        int child_deletes = 0;
        TypedDomPool<SnapshotPoolPayload, 8> pool(ElementType::NOTE);

        // Fill 7 of 8 slots in chunk 0, leaving slot 7 unused and slot 2 freed (hole).
        loia::Vec<DomId> base_ids;
        for (int i = 0; i < 7; ++i) {
            auto [id, ptr] = pool.emplace(&clear_calls, &child_deletes, loia::format("base_{}", i), loia::Vec<int>{});
            REQUIRE(ptr != nullptr);
            base_ids.push_back(id);
        }
        pool.destroy(pool.get(base_ids[2]), base_ids[2].index());
        REQUIRE(pool.chunk_count() == 1u);

        auto snap = pool.capture_snapshot();

        // Case A: allocate in hole (slot 2) and destroy it before rollback.
        auto [case_a_id, case_a_ptr] = pool.emplace(&clear_calls, &child_deletes, "case_a", loia::Vec<int>{});
        REQUIRE(case_a_id.index() == 2u);
        pool.destroy(case_a_ptr, case_a_id.index());

        // Case B: allocate slot 2 again and slot 7 (still live at rollback).
        auto [case_b_hole_id, case_b_hole_ptr] = pool.emplace(&clear_calls, &child_deletes, "case_b_hole", loia::Vec<int>{});
        REQUIRE(case_b_hole_id.index() == 2u);
        REQUIRE(case_b_hole_ptr != nullptr);
        auto [case_b_fresh_id, case_b_fresh_ptr] = pool.emplace(&clear_calls, &child_deletes, "case_b_fresh", loia::Vec<int>{});
        REQUIRE(case_b_fresh_id.index() == 7u);
        REQUIRE(case_b_fresh_ptr != nullptr);

        // Extra chunk (chunk 1): allocate slot 8, then roll back so chunk 1 is popped.
        auto [extra_chunk_id, extra_chunk_ptr] = pool.emplace(&clear_calls, &child_deletes, "extra", loia::Vec<int>{});
        REQUIRE(extra_chunk_id.index() == 8u);
        REQUIRE(extra_chunk_ptr != nullptr);
        REQUIRE(pool.chunk_count() == 2u);

        pool.restore_snapshot(loia::move(snap));
        REQUIRE(pool.chunk_count() == 1u);

        // Subsequent allocations reuse slot 2, slot 7, and chunk 1 slot 8, all with strictly higher generations.
        auto [next_hole_id, next_hole_ptr] = pool.emplace(&clear_calls, &child_deletes, "after_hole", loia::Vec<int>{});
        REQUIRE(next_hole_ptr != nullptr);
        CHECK(next_hole_id.index() == 2u);
        CHECK(next_hole_id.generation() > case_a_id.generation());
        CHECK(next_hole_id.generation() > case_b_hole_id.generation());
        CHECK(pool.get(case_a_id) == nullptr);
        CHECK(pool.get(case_b_hole_id) == nullptr);

        auto [next_fresh_id, next_fresh_ptr] = pool.emplace(&clear_calls, &child_deletes, "after_fresh", loia::Vec<int>{});
        REQUIRE(next_fresh_ptr != nullptr);
        CHECK(next_fresh_id.index() == 7u);
        CHECK(next_fresh_id.generation() > case_b_fresh_id.generation());
        CHECK(pool.get(case_b_fresh_id) == nullptr);

        auto [next_extra_id, next_extra_ptr] = pool.emplace(&clear_calls, &child_deletes, "after_extra", loia::Vec<int>{});
        REQUIRE(next_extra_ptr != nullptr);
        CHECK(next_extra_id.index() == 8u);
        CHECK(next_extra_id.generation() > extra_chunk_id.generation());
        CHECK(pool.get(extra_chunk_id) == nullptr);

        loia::Vec<DomId> all_live;
        pool.for_each_live([&](DomId id, SnapshotPoolPayload &) { all_live.push_back(id); });
        for (DomId id : all_live) pool.destroy(pool.get(id), id.index());
        CHECK(pool.empty());
    }
}

TEST("ScoreCheckpointTest/RollbackWithPreExistingDetachedRootsFromNormalization") {
    // Subcase A: Pre-existing deferred root in MutationSession::detached_roots before a failing Atomic batch
    // must be flushed prior to checkpoint capture so it is never resurrected orphaned on rollback.
    {
        auto doc = open_golden("hairpins_and_repeats.mscx");
        REQUIRE(doc);
        MasterScore &master = master_of(**doc);
        master.ensure_layout();
        REQUIRE(master.sanity_check().has_value());

        const loia::u64 baseline_live = master.dom_pool()->total_live();
        const loia::usize baseline_eids = master.eid_register()->size();

        StaffText *orphan = Factory::create_staff_text(master.dummy());
        REQUIRE(orphan != nullptr);
        REQUIRE(orphan->pool_kind() == DomPoolKind::AuthoredPool);
        const DomId orphan_id = orphan->dom_id();
        master.mutation_session()->retire_source(*orphan);
        REQUIRE(master.dom_pool()->total_live() == baseline_live + 1);
        REQUIRE(master.mutation_session()->detached().has_sources());

        const auto res = (*doc)->edit(make_batch(engrave::InsertMeasures{loia::nullopt, 1}, runtime_fail_op(0)), engrave::EditOptions{});
        REQUIRE(res, "{}", res.error().message.c_str());
        REQUIRE(res->rejection);
        CHECK(!res->rejection->error.poisoned);

        CHECK(master.dom_pool()->get_object(orphan_id) == nullptr);
        CHECK(master.dom_pool()->total_live() == baseline_live);
        CHECK(master.eid_register()->size() == baseline_eids);
        CHECK(!master.mutation_session()->detached().has_sources());
        master.ensure_layout();
        REQUIRE(master.sanity_check().has_value());
    }

    // Layout must leave a detached excerpt alive until the batch rolls back.
    {
        auto doc = open_path(fixture_path("engrave/tests/data/write470/excerpts.mscx"));
        REQUIRE(doc);
        MasterScore &master = master_of(**doc);
        master.ensure_layout();
        REQUIRE(!master.excerpts().empty());
        Excerpt *orig_ex0 = master.excerpts().front();
        Score *orig_ex0_score = orig_ex0->excerpt_score();
        REQUIRE(orig_ex0_score != nullptr);
        const loia::usize baseline_excerpts = master.excerpts().size();
        const loia::u64 baseline_live = master.dom_pool()->total_live();

        ScoreCheckpoint cp = ScoreCheckpoint::capture(master);
        {
            ScopedDeferCleanupDetached defer_cleanup(master.mutation_session());
            master.mutation_session()->begin();
            mutate_remove_excerpt(orig_ex0);
            REQUIRE(master.excerpts().size() == baseline_excerpts - 1);
            REQUIRE(master.mutation_session()->detached().has_sources());

            // Force a full layout pass while the edit still owns detached objects.
            master.set_layout_all();
            master.ensure_layout();
            CHECK(master.mutation_session()->detached().has_sources());

            loia::move(cp).rollback(master);
            master.mutation_session()->end_for_rollback();
        }

        REQUIRE(master.excerpts().size() == baseline_excerpts);
        CHECK(master.excerpts().front() == orig_ex0);
        CHECK(master.excerpts().front()->excerpt_score() == orig_ex0_score);
        CHECK(master.dom_pool()->total_live() == baseline_live);
        master.ensure_layout();
        orig_ex0_score->ensure_layout();
        REQUIRE(master.sanity_check().has_value());
    }
}

TEST("ScoreCheckpointTest/RollbackWithPendingLayoutPostponedDeletions") {
    auto doc = open_golden("hairpins_and_repeats.mscx");
    REQUIRE(doc);
    MasterScore &master = master_of(**doc);
    master.ensure_layout();
    REQUIRE(master.sanity_check().has_value());
    auto *lds = master.layout_data_store();
    REQUIRE(lds != nullptr);

    const loia::u64 baseline_authored_live = master.dom_pool()->total_live();

    // Subcase A: LayoutPool item parked in postponed_deletions_ BEFORE capture is flushed cleanly.
    {
        Clef *pre_clef = nullptr;
        {
            ScopedLayoutAllocation layout_alloc(&master);
            pre_clef = Factory::create_clef(master.dummy());
        }
        REQUIRE(pre_clef != nullptr);
        REQUIRE(pre_clef->pool_kind() == DomPoolKind::LayoutPool);
        const DomId pre_id = pre_clef->dom_id();
        pre_clef->delete_later();
        REQUIRE(lds->dom_pool().get_object(pre_id) == pre_clef);

        const auto res = (*doc)->edit(make_batch(engrave::InsertMeasures{loia::nullopt, 1}, runtime_fail_op(0)), engrave::EditOptions{});
        REQUIRE(res, "{}", res.error().message.c_str());
        REQUIRE(res->rejection);
        CHECK(lds->dom_pool().get_object(pre_id) == nullptr);
        CHECK(lds->dom_pool().total_live() == 0u);
        CHECK(master.dom_pool()->total_live() == baseline_authored_live);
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
        REQUIRE(mid_layout_clef != nullptr);
        REQUIRE(mid_layout_clef->pool_kind() == DomPoolKind::LayoutPool);
        const DomId mid_layout_id = mid_layout_clef->dom_id();
        mid_layout_clef->delete_later();

        StaffText *mid_authored = Factory::create_staff_text(master.dummy());
        REQUIRE(mid_authored != nullptr);
        REQUIRE(mid_authored->pool_kind() == DomPoolKind::AuthoredPool);
        mid_authored->delete_later();

        loia::move(cp).rollback(master);
        master.mutation_session()->end_for_rollback();

        CHECK(lds->dom_pool().get_object(mid_layout_id) == nullptr);
        CHECK(lds->dom_pool().total_live() == 0u);
        CHECK(master.dom_pool()->total_live() == baseline_authored_live);
        CHECK(!master.mutation_session()->detached().has_layout());
        CHECK(!master.mutation_session()->detached().has_sources());
        master.ensure_layout();
        REQUIRE(master.sanity_check().has_value());
    }
}

TEST("ScoreCheckpointTest/RollbackPurgesLayoutSideSlotsFromEidRegister") {
    const auto verify_purge = [](engrave::Document &doc, EngravingObject &layout_obj) {
        MasterScore &master = master_of(doc);
        REQUIRE(layout_obj.pool_kind() == DomPoolKind::LayoutPool);
        const SourceHandle master_handle = master.eid_register()->handle_of(&master);
        REQUIRE(master_handle.is_valid());

        const SourceHandle handle = master.eid_register()->enroll(layout_obj);
        const EID eid = master.eid_register()->new_eid_for_item(&layout_obj);
        REQUIRE(handle.is_valid());
        REQUIRE(handle.id.type() == ElementType::INVALID);
        REQUIRE(master.eid_register()->item_from_handle(handle) == &layout_obj);
        REQUIRE(master.eid_register()->item_from_eid(eid) == &layout_obj);

        const auto res = doc.edit(make_batch(engrave::InsertMeasures{loia::nullopt, 1}, runtime_fail_op(0)), engrave::EditOptions{});
        REQUIRE(res, "{}", res.error().message.c_str());
        REQUIRE(res->rejection);

        CHECK(master.eid_register()->item_from_handle(handle) == nullptr);
        CHECK(master.eid_register()->item_from_eid(eid) == nullptr);
        CHECK(master.eid_register()->item_from_handle(master_handle) == &master);
        for (const auto &[entry_eid, obj] : master.eid_register()->entries()) {
            REQUIRE(obj != nullptr, "{}", entry_eid.to_string().c_str());
            REQUIRE(obj->type_name() != nullptr);
            CHECK(obj->type_name()[0] != '\0');
        }
        master.ensure_layout();
        REQUIRE(master.sanity_check().has_value());
    };

    // Subcase A: Enrolled layout-owned Page destroyed by LayoutDataStore::clear() on rollback.
    {
        auto doc = open_golden("hairpins_and_repeats.mscx");
        REQUIRE(doc);
        MasterScore &master = master_of(**doc);
        master.ensure_layout();
        REQUIRE(!master.pages().empty());
        REQUIRE(master.pages().front() != nullptr);
        verify_purge(**doc, *master.pages().front());
    }

    // Subcase B: Enrolled clone_layout() copy from MMRest layout destroyed on rollback.
    {
        auto doc = open_path(fixture_path("tests/data/inputs/mmr-boundary.mscx"));
        REQUIRE(doc);
        MasterScore &master = master_of(**doc);
        master.ensure_layout();

        EngravingItem *layout_clone = nullptr;
        for (Measure *m = master.first_measure(); m && !layout_clone; m = m->next_measure()) {
            for (Segment *s = m->first(); s && !layout_clone; s = s->next()) {
                for (EngravingItem *el : s->elist()) {
                    if (el && (layout_clone = master.layout_copy(*el))) break;
                }
            }
        }
        REQUIRE(layout_clone != nullptr);
        verify_purge(**doc, *layout_clone);
    }
}

TEST("ScoreCheckpointTest/UnchangedStyleChordListAndEidRegisterImagesAreSharedOnSingleNoteEdit") {
    auto doc = open_golden("linked_parts.mscx");
    REQUIRE(doc);
    MasterScore &master = master_of(**doc);
    for (Score *sc : master.score_list()) sc->ensure_layout();
    REQUIRE(!master.excerpts().empty());
    loia::usize score_count = 1;
    for (Excerpt *ex : master.excerpts()) score_count += ex->excerpt_score() ? 1u : 0u;

    // The first checkpoint copies every style and chord list once.
    {
        const ScoreCheckpoint first = ScoreCheckpoint::capture(master);
        CHECK(first.stats().styles_copied == score_count);
        CHECK(first.stats().chord_lists_copied == score_count);
        CHECK(first.stats().eid_register_copied);
    }
    // Another checkpoint of unchanged scores shares all three images.
    {
        const ScoreCheckpoint again = ScoreCheckpoint::capture(master);
        CHECK(again.stats().styles_copied == 0u);
        CHECK(again.stats().chord_lists_copied == 0u);
        CHECK(!again.stats().eid_register_copied);
    }

    // A committed single-note edit, laid out like an editor session, leaves them shared too.
    const auto note_id = engrave::harness::find_id(**doc, "Note");
    const auto edited = (*doc)->edit(make_batch(engrave::SetPitch{note_id, 67, 15}), engrave::EditOptions{});
    REQUIRE(edited, "{}", edited.error().message.c_str());
    REQUIRE(!edited->rejection);
    for (Score *sc : master.score_list()) sc->ensure_layout();
    {
        const ScoreCheckpoint after_note = ScoreCheckpoint::capture(master);
        CHECK(after_note.stats().styles_copied == 0u);
        CHECK(after_note.stats().chord_lists_copied == 0u);
    }

    // A style edit retires only the edited score's image.
    const auto ex0 = engrave::from_engine(master.excerpts().front()->excerpt_score()->eid());
    const auto styled = (*doc)->edit(make_batch(engrave::SetStyle{engrave::ScoreSel{ex0}, "pageWidth", 9.25}), engrave::EditOptions{});
    REQUIRE(styled, "{}", styled.error().message.c_str());
    REQUIRE(!styled->rejection);
    {
        const ScoreCheckpoint after_style = ScoreCheckpoint::capture(master);
        CHECK(after_style.stats().styles_copied == 1u);
        CHECK(after_style.stats().chord_lists_copied == 0u);
    }
}

TEST("ScoreCheckpointTest/SharedImagesRollBackStyleChordListEidPoolAndExcerptEdits") {
    auto doc = open_path(fixture_path("engrave/tests/data/write470/excerpts.mscx"));
    REQUIRE(doc.has_value());
    MasterScore &master = master_of(**doc);
    for (Score *sc : master.score_list()) sc->ensure_layout();
    REQUIRE(!master.excerpts().empty());
    Excerpt *ex0 = master.excerpts().front();
    Score *ex0_score = ex0->excerpt_score();
    REQUIRE(ex0_score != nullptr);
    REQUIRE(master.sanity_check().has_value());

    const loia::String baseline_mscx = export_mscx_bytes(**doc);
    const loia::u64 baseline_live = master.dom_pool()->total_live();
    const loia::u32 baseline_links = master.link_pool()->live_group_count();
    const loia::usize baseline_measures = master.nmeasures();
    const loia::String baseline_ex0_name = ex0->name();
    const auto baseline_entries = [&] {
        loia::Vec<loia::String> entries;
        for (const auto &[eid, obj] : master.eid_register()->entries()) {
            entries.push_back(loia::format("{} {}", eid.to_string().c_str(), obj ? obj->type_name() : "null"));
        }
        loia::sort(entries.begin(), entries.end());
        return entries;
    };
    const auto entries_before = baseline_entries();

    const PropertyValue master_dist = master.style().style_v(Sid::STAFF_DISTANCE);
    const PropertyValue ex0_width = ex0_score->style().style_v(Sid::PAGE_WIDTH);
    const loia::u64 master_style_rev = master.style().revision();
    const loia::u64 ex0_style_rev = ex0_score->style().revision();
    const loia::usize chord_count = static_cast<const Score &>(master).chord_list()->size();
    const bool custom_list = static_cast<const Score &>(master).chord_list()->custom_chord_list();
    const loia::u64 chord_rev = master.chord_list_revision();

    Measure *first_m = master.first_measure();
    REQUIRE(first_m != nullptr);
    Note *note = nullptr;
    for (Segment *s = first_m->first(SegmentType::CHORD_REST); s && !note; s = s->next(SegmentType::CHORD_REST)) {
        if (EngravingItem *el = s->element(0); el && el->is_chord()) note = to_chord(el)->notes().front();
    }
    REQUIRE(note != nullptr);
    const DomId note_id = note->dom_id();
    const int pitch = note->pitch();

    // Warm the images, then roll back twice: once after editing every kind of
    // captured state, once right after a rollback when the live values again
    // carry the image revisions.
    { const ScoreCheckpoint warm = ScoreCheckpoint::capture(master); }
    for (int round = 0; round < 2; ++round) {
        INFO("round {}", round);
        ScoreCheckpoint cp = ScoreCheckpoint::capture(master);
        CHECK(cp.stats().styles_copied == 0u);
        CHECK(cp.stats().chord_lists_copied == 0u);

        master.mutation_session()->begin();
        master.style().set(Sid::STAFF_DISTANCE, Spatium(13.5));
        ex0_score->style().set(Sid::PAGE_WIDTH, 7.75);
        master.chord_list()->set_custom_chord_list(!custom_list);
        master.chord_list()->emplace(-987654, loia::make_box<ChordDescription>(-987654));
        note->set_pitch(pitch + 3);
        note->set_tpc_from_pitch();
        master.append_measures(2);
        if (Measure *last_m = master.last_measure(); last_m && last_m != first_m) master.remove_measures(last_m, last_m);
        ex0->set_name("RenamedBeforeRollback");
        loia::ignore = master.eid_register()->new_eid_for_item(note);
        CHECK(master.style().revision() != master_style_rev);
        CHECK(master.chord_list_revision() != chord_rev);

        loia::move(cp).rollback(master);
        master.mutation_session()->end(true);

        CHECK(master.style().style_v(Sid::STAFF_DISTANCE) == master_dist);
        CHECK(ex0_score->style().style_v(Sid::PAGE_WIDTH) == ex0_width);
        CHECK(master.style().revision() == master_style_rev);
        CHECK(ex0_score->style().revision() == ex0_style_rev);
        CHECK(static_cast<const Score &>(master).chord_list()->size() == chord_count);
        CHECK(static_cast<const Score &>(master).chord_list()->custom_chord_list() == custom_list);
        CHECK(static_cast<const Score &>(master).chord_list()->description(-987654) == nullptr);
        CHECK(master.chord_list_revision() == chord_rev);
        CHECK(master.excerpts().front() == ex0);
        CHECK(ex0->name() == baseline_ex0_name);
        CHECK(master.dom_pool()->total_live() == baseline_live);
        CHECK(master.link_pool()->live_group_count() == baseline_links);
        CHECK(master.nmeasures() == baseline_measures);
        CHECK(baseline_entries() == entries_before);
        note = master.dom_pool()->get_concrete<Note>(note_id);
        REQUIRE(note != nullptr);
        CHECK(note->pitch() == pitch);
        for (Score *sc : master.score_list()) sc->ensure_layout();
        REQUIRE(master.sanity_check().has_value());
        CHECK(export_mscx_bytes(**doc) == baseline_mscx);
    }

    // Restored values carry their image revisions again, so the next checkpoint copies neither.
    const ScoreCheckpoint after = ScoreCheckpoint::capture(master);
    CHECK(after.stats().styles_copied == 0u);
    CHECK(after.stats().chord_lists_copied == 0u);
}

TEST("ScoreCheckpointTest/AtomicRollbackAfterCommittedEditsReusesImagesExactly") {
    auto doc = open_golden("linked_parts.mscx");
    REQUIRE(doc);
    MasterScore &master = master_of(**doc);
    const auto note_id = engrave::harness::find_id(**doc, "Note");
    const auto chord_id = engrave::harness::find_id(**doc, "Chord");
    const auto ex0 = engrave::from_engine(master.excerpts().front()->excerpt_score()->eid());

    // Committed edits leave the score/excerpt images cached in the live scores.
    const auto committed = (*doc)->edit(make_batch(engrave::SetPitch{note_id, 64, 18}), engrave::EditOptions{});
    REQUIRE(committed, "{}", committed.error().message.c_str());
    REQUIRE(!committed->rejection);
    verify_atomic_rollback(**doc,
                           make_batch(engrave::SetStyle{loia::nullopt, "staffDistance", 9.5},
                                      engrave::SetStyle{engrave::ScoreSel{ex0}, "pageWidth", 9.0}, engrave::SetPitch{note_id, 70, 12},
                                      engrave::InsertMeasures{loia::nullopt, 2}, engrave::Remove{chord_id}),
                           "StyleExcerptPoolAfterCommit", true);
    // The same failing batch again, now against images restored by the previous rollback.
    verify_atomic_rollback(**doc,
                           make_batch(engrave::SetStyle{engrave::ScoreSel{ex0}, "pageWidth", 8.5}, engrave::SetPitch{note_id, 71, 19},
                                      engrave::InsertMeasures{loia::nullopt, 1}),
                           "StyleExcerptPoolAfterRollback");
    // A failing batch that leaves styles untouched restores without copying them back.
    verify_atomic_rollback(**doc, make_batch(engrave::SetPitch{note_id, 62, 16}, engrave::Remove{chord_id}), "PoolOnlyAfterRollback");
}
