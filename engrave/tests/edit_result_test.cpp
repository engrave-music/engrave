// SPDX-License-Identifier: GPL-3.0-only
#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave;
import engrave.score.types;
import engrave.score.dom;
import engrave.score.editing;
import engrave.api.internal;
import engrave.test_core;

using namespace engrave::score;
using namespace read_test;
using engrave::harness::open_golden;

namespace {

loia::String export_mscx_bytes(engrave::Document &doc) {
    auto exported = doc.export_score({.format = engrave::Format::MSCX});
    CHECK(exported, "{}", (exported ? "" : exported.error().message.c_str()));
    if (!exported) return {};
    return loia::String(reinterpret_cast<const char *>(exported->data()), exported->size());
}

engrave::Batch make_batch(loia::Vec<engrave::Op> ops) {
    engrave::Batch batch;
    batch.ops = loia::move(ops);
    return batch;
}

} // namespace

TEST("EditResultTest/ConvertedResultProducersReturnEditRejected") {
    // 1. EditTimeSig::add_time_sig rejects splitting a tuplet via Result<void> (EDIT_REJECTED).
    {
        auto doc = open_golden("hairpins_and_repeats.mscx");
        REQUIRE(doc);
        MasterScore &master = master_of(**doc);

        // Place a triplet on beat 1 of measure 0 (occupies 1/2 whole note = 2 beats of 4/4).
        engrave::Batch setup;
        const auto pos = engrave::RelativePosition{engrave::MeasureIndex{0}, 0, 0, {0, 1}};
        setup.ops.push_back(engrave::EnterNotes{
            .at = pos,
            .duration = {1, 2},
            .pitches = loia::Vec<engrave::Pitch>::of(engrave::Pitch{60}),
        });
        setup.ops.push_back(engrave::AddTuplet{
            .first = engrave::ElementAt{.at = pos},
            .last = engrave::ElementAt{.at = pos},
            .actual = 3,
            .normal = 2,
        });
        auto setup_res = (*doc)->edit(setup, engrave::EditOptions{.mode = engrave::EditMode::Atomic});
        REQUIRE(setup_res, "{}", setup_res.error().message.c_str());
        REQUIRE(!setup_res->rejection);

        // Changing meter to 3/8 splits the 1/2-note tuplet across a barline.
        engrave::Batch fail_ts;
        fail_ts.ops.push_back(engrave::SetTimeSig{.measure = engrave::MeasureIndex{0}, .sig = {3, 8}});
        auto ts_res = (*doc)->edit(fail_ts, engrave::EditOptions{.mode = engrave::EditMode::Atomic});
        REQUIRE(ts_res, "{}", ts_res.error().message.c_str());
        REQUIRE(ts_res->rejection);
        CHECK(ts_res->rejection->error.code == engrave::ErrorCode::EDIT_REJECTED);
        CHECK(ts_res->rejection->error.message == "the engine refused it: CANNOT_SPLIT_TUPLET");

        // Direct engine call also returns Result<void> with EDIT_REJECTED.
        {
            Command cmd(master);
            TimeSig *temp = Factory::create_time_sig(master.dummy());
            temp->set_sig(Fraction(3, 8), TimeSigType::NORMAL);
            auto direct = EditTimeSig::add_time_sig(&master, master.first_measure(), 0, temp, false);
            REQUIRE(!direct);
            CHECK(direct.error().code == engrave::ErrorCode::EDIT_REJECTED);
            CHECK(direct.error().message == "the engine refused it: CANNOT_SPLIT_TUPLET");
        }
        CHECK(verify_rhythm(master).empty());
    }

    // 2. MasterScore::insert_measure, Score::insert_box, and Score::change_bar_line_type
    //    return EDIT_REJECTED (CANNOT_SPLIT_MEASURE_REPEAT) when splitting a 2-measure repeat.
    {
        auto doc = open_golden("hairpins_and_repeats.mscx");
        REQUIRE(doc);
        MasterScore &master = master_of(**doc);
        Measure *m0 = master.first_measure();
        REQUIRE(m0 != nullptr);
        Measure *m1 = m0->next_measure();
        REQUIRE(m1 != nullptr);

        {
            Command cmd(master);
            master.change_measure_repeat_count(m0, 1, 0);
            master.change_measure_repeat_count(m1, 2, 0);
            cmd.commit();
        }
        REQUIRE(m1->is_measure_repeat_group_with_prev_m(0));
        REQUIRE(m0->is_measure_repeat_group_with_next_m(0));

        {
            Command cmd(master);
            auto ins_m = master.insert_measure(m1);
            REQUIRE(!ins_m);
            CHECK(ins_m.error().code == engrave::ErrorCode::EDIT_REJECTED);
            CHECK(ins_m.error().message == "the engine refused it: CANNOT_SPLIT_MEASURE_REPEAT");

            auto ins_box = master.insert_box(ElementType::VBOX, m1);
            REQUIRE(!ins_box);
            CHECK(ins_box.error().code == engrave::ErrorCode::EDIT_REJECTED);
            CHECK(ins_box.error().message == "the engine refused it: CANNOT_SPLIT_MEASURE_REPEAT");

            if (BarLine *end_bl = m0->end_bar_line()) {
                auto ch_bl = master.change_bar_line_type(end_bl, BarLineType::END_REPEAT, true, true);
                REQUIRE(!ch_bl);
                CHECK(ch_bl.error().code == engrave::ErrorCode::EDIT_REJECTED);
                CHECK(ch_bl.error().message == "the engine refused it: CANNOT_SPLIT_MEASURE_REPEAT");
            }
        }
    }

    // 3. EditMeasure::resize and ScoreRange::write return clean Result errors.
    {
        auto doc = open_golden("hairpins_and_repeats.mscx");
        REQUIRE(doc);
        MasterScore &master = master_of(**doc);
        Measure *m0 = master.first_measure();
        REQUIRE(m0 != nullptr);

        auto bad_len = EditMeasure::resize(*m0, Fraction(0, 1), false);
        REQUIRE(!bad_len);
        CHECK(bad_len.error().code == engrave::ErrorCode::INVALID_ARGUMENT);

        // ScoreRange::write into the last measure with a 2-measure read returns CORRUPTED_MEASURE.
        Measure *last = master.last_measure();
        REQUIRE(last != nullptr);
        Measure *m1 = m0->next_measure();
        REQUIRE(m1 != nullptr);
        ScoreRange range;
        range.read(m0->first(), m1->first());
        const auto single_measure = range.ticks();
        range.read(m0->first(), m1->next_measure() ? m1->next_measure()->first() : nullptr);
        CHECK(range.ticks() > single_measure);
        {
            ScoreCheckpoint cp = ScoreCheckpoint::capture(master);
            master.mutation_session()->begin();
            auto written = range.write(&master, last->tick());
            REQUIRE(!written);
            CHECK(written.error().code == engrave::ErrorCode::EDIT_REJECTED);
            CHECK(written.error().message == "the engine refused it: CORRUPTED_MEASURE");
            loia::move(cp).rollback(master);
            master.mutation_session()->end_for_rollback();
        }
        REQUIRE(master.sanity_check().has_value());
    }
}

TEST("EditResultTest/AtomicBatchSetKeySigAndFailingOpRestoresCheckpoint") {
    auto doc = open_golden("hairpins_and_repeats.mscx");
    REQUIRE(doc);
    MasterScore &master = master_of(**doc);
    master.ensure_layout();
    REQUIRE(master.sanity_check().has_value());

    const loia::String baseline_xml = export_mscx_bytes(**doc);
    const loia::u64 baseline_live = master.dom_pool()->total_live();
    const loia::usize baseline_eids = master.eid_register()->size();

    // 1. Atomic batch [SetKeySig, failing op] rolls back completely with zero leaks or detached residue.
    {
        loia::Vec<engrave::Op> ops;
        ops.push_back(engrave::SetKeySig{.measure = engrave::MeasureIndex{0}, .key = 3});
        ops.push_back(engrave::SetKeySig{.measure = engrave::MeasureIndex{1}, .key = -2});
        // Runtime failure on op 2: measure index far past end of score.
        ops.push_back(engrave::SetKeySig{.measure = engrave::MeasureIndex{9999}, .key = 1});

        auto res = (*doc)->edit(make_batch(loia::move(ops)), engrave::EditOptions{.mode = engrave::EditMode::Atomic});
        REQUIRE(res, "{}", res.error().message.c_str());
        REQUIRE(res->rejection);
        CHECK(res->rejection->op_index == 2u);
        CHECK(!res->rejection->error.poisoned);

        CHECK(export_mscx_bytes(**doc) == baseline_xml);
        CHECK(master.dom_pool()->total_live() == baseline_live);
        CHECK(master.eid_register()->size() == baseline_eids);
        CHECK(!master.mutation_session()->detached().has_sources());
        CHECK(!master.mutation_session()->detached().has_layout());
        master.ensure_layout();
        REQUIRE(master.sanity_check().has_value());
    }

    // 2. Direct apply_change_key_sig(..., evt_in_staff=false) routes removal through mutate_remove_element
    //    and DetachedStore::retire_source so ScoreCheckpoint rollback restores the KeySig & Segment cleanly.
    {
        // First commit a key signature at measure 1 so there is an authored KeySig + Segment to remove.
        loia::Vec<engrave::Op> add_ks;
        add_ks.push_back(engrave::SetKeySig{.measure = engrave::MeasureIndex{1}, .key = 2});
        auto added = (*doc)->edit(make_batch(loia::move(add_ks)), engrave::EditOptions{.mode = engrave::EditMode::Atomic});
        REQUIRE(added, "{}", added.error().message.c_str());
        REQUIRE(!added->rejection);
        master.ensure_layout();

        Measure *m1 = master.first_measure()->next_measure();
        REQUIRE(m1 != nullptr);
        Segment *ks_seg = m1->find_segment(SegmentType::KEY_SIG, m1->tick());
        REQUIRE(ks_seg != nullptr);
        KeySig *ks = to_key_sig(ks_seg->element(0));
        REQUIRE(ks != nullptr);

        const loia::String before_rollback_xml = export_mscx_bytes(**doc);
        const loia::u64 live_before = master.dom_pool()->total_live();

        ScoreCheckpoint cp = ScoreCheckpoint::capture(master);
        master.mutation_session()->begin();
        apply_change_key_sig(ks, ks->key_sig_event(), ks->show_courtesy(), /*evt_in_staff=*/false);
        CHECK(master.mutation_session()->detached().has_sources());
        CHECK(!master.mutation_session()->detached().has_layout());

        loia::move(cp).rollback(master);
        master.mutation_session()->end_for_rollback();

        CHECK(!master.mutation_session()->detached().has_sources());
        CHECK(!master.mutation_session()->detached().has_layout());
        CHECK(master.dom_pool()->total_live() == live_before);
        CHECK(export_mscx_bytes(**doc) == before_rollback_xml);
        master.ensure_layout();
        REQUIRE(master.sanity_check().has_value());
    }
}
