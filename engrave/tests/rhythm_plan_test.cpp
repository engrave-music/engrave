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
using read_test::master_of;

namespace {

template <typename... Args>
engrave::Batch make_batch(Args &&...ops) {
    return engrave::Batch{.ops = loia::Vec<engrave::Op>::of(engrave::Op(loia::forward<Args>(ops))...)};
}

engrave::Result<loia::Box<engrave::Document>> open_xml(loia::StrView xml) {
    return engrave::test::core_env().engine->open(loia::as_bytes(loia::Span<const char>(xml.data(), xml.size())));
}

loia::String piano_xml(loia::StrView measures) {
    loia::String xml = R"(<museScore version="5.00"><Score><Division>480</Division>)"
                       R"(<Part id="1"><Staff/><trackName>Piano</trackName><Instrument id="piano"/></Part><Staff id="1">)";
    xml.append(measures);
    xml += "</Staff></Score></museScore>";
    return xml;
}

loia::Box<engrave::Document> blank_bars(int count = 2) {
    loia::String measures;
    for (int i = 0; i < count; ++i) {
        measures += "<Measure><voice>";
        if (i == 0) measures += "<TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>";
        measures += "<Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></Measure>";
    }
    auto doc = open_xml(piano_xml(measures));
    if (!doc) loia::panic(loia::format("blank_bars failed: {}", doc.error().message));
    return loia::move(*doc);
}

Chord *chord_at(Score &score, Fraction tick, track_idx_t track = 0) {
    auto *cr = score.find_cr(tick, track);
    return cr && cr->is_chord() ? to_chord(cr) : nullptr;
}

loia::Vec<NoteVal> single_note(int pitch) { return loia::Vec<NoteVal>::of(NoteVal(pitch)); }

} // namespace

TEST("TypedMutations/MeterIdentityNoOpAndRhythmTracking") {
    auto doc = blank_bars();
    auto &master = master_of(*doc);
    auto &bar = *master.first_measure();
    auto &rest = *to_chord_rest(bar.first(SegmentType::CHORD_REST)->element(0));
    auto &state = master.cmd_state();
    auto *session = master.mutation_session();
    session->begin();
    bar.set_generated(true);
    mutate_measure_timesig(bar, bar.timesig());
    CHECK(bar.generated());
    CHECK(state.mutation_count == 0u);

    // Preserve the written meter even when its duration does not change.
    const Fraction equivalent = bar.timesig().identical({4, 4}) ? Fraction(2, 2) : Fraction(4, 4);
    mutate_measure_timesig(bar, equivalent);
    CHECK(bar.timesig().identical(equivalent));
    CHECK(!bar.generated());
    CHECK(state.mutation_count == 2u);
    CHECK(state.changes.changed_property_id_set.contains(Pid::TIMESIG_NOMINAL));
    CHECK(state.changes.changed_property_id_set.contains(Pid::GENERATED));

    mutate_chordrest_duration(rest, {1, 2});
    CHECK(session->impact.rows.contains(RhythmRowId{master.dom_id(), bar.dom_id()}));
    const auto writes = state.mutation_count;
    mutate_chordrest_duration(rest, {1, 2});
    CHECK(state.mutation_count == writes);
    session->end(true);
}

TEST("RhythmPlan/TimeDomainConversionsAndExactDurationList") {
    constexpr loia::StrView stretched_xml = R"(<museScore version="4.70"><Score><Division>480</Division>
<Part id="1"><Staff/><Staff/><trackName>Piano</trackName><Instrument id="piano"/></Part>
<Staff id="1"><Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
<Rest><durationType>measure</durationType></Rest></voice></Measure></Staff>
<Staff id="2"><Measure><voice><TimeSig><sigN>8</sigN><sigD>4</sigD><stretchN>2</stretchN><stretchD>1</stretchD></TimeSig>
<Rest><durationType>measure</durationType></Rest></voice></Measure></Staff>
</Score></museScore>)";
    auto doc = open_xml(stretched_xml);
    REQUIRE(doc);
    MasterScore &master = master_of(**doc);
    const Staff &normal = *master.staff(0);
    const Staff &stretched = *master.staff(1);

    // Regular staff (1:1 stretch, no tuplet).
    const auto e_reg = elapsed_duration(WrittenDuration{{1, 4}}, nullptr, normal, {0, 1});
    CHECK(e_reg.value == Fraction(1, 4));
    const auto w_reg = written_duration_from_elapsed(e_reg, nullptr, normal, {0, 1});
    REQUIRE(w_reg.has_value());
    CHECK(w_reg->value == Fraction(1, 4));

    // Stretched staff (2:1 stretch): written 1/2 takes 1/4 elapsed score time.
    const auto e_str = elapsed_duration(WrittenDuration{{1, 2}}, nullptr, stretched, {0, 1});
    CHECK(e_str.value == Fraction(1, 4));
    const auto w_str = written_duration_from_elapsed(e_str, nullptr, stretched, {0, 1});
    REQUIRE(w_str.has_value());
    CHECK(w_str->value == Fraction(1, 2));

    // Exact duration list checks.
    CHECK(is_exact_duration_list(Fraction(1, 4)));
    CHECK(is_exact_duration_list(Fraction(5, 8)));
    CHECK(is_exact_duration_list(Fraction(7, 16)));
    CHECK(is_exact_duration_list(Fraction(1, 1024)));
    CHECK(!is_exact_duration_list(Fraction(0, 1)));
    CHECK(!is_exact_duration_list(Fraction(-1, 4)));
    CHECK(!is_exact_duration_list(Fraction(1, 3)));
    CHECK(!is_exact_duration_list(Fraction(1, 2048)));
}

TEST("RhythmPlan/RegularPickupCrossBarlineAndStretchedStaff") {
    // 1. Regular bar entry + measure_local flag + exact realized handles.
    {
        auto doc = blank_bars(2);
        MasterScore &master = master_of(*doc);
        auto *session = master.mutation_session();
        session->begin();
        const RhythmRequest req{
            .kind = RhythmRequest::Kind::ENTER,
            .score = &master,
            .track = 0,
            .tick = {1, 4},
            .duration = {{1, 4}},
            .notes = loia::Vec<NoteVal>::of(NoteVal(60), NoteVal(64)),
        };
        auto plan = plan_rhythm(req);
        REQUIRE(plan, "{}", plan ? "" : plan.error().message.c_str());
        CHECK(plan->measure_local);
        CHECK(!plan->crosses_barline);
        CHECK(plan->slices.size() == 1u);
        CHECK(plan->total_elapsed.value == Fraction(1, 4));
        CHECK(master.cmd_state().mutation_count == 0u);

        auto applied = apply_rhythm(*plan, *session);
        REQUIRE(applied, "{}", applied ? "" : applied.error().message.c_str());
        CHECK(applied->chord_rests.size() == 1u);
        CHECK(applied->notes.size() == 2u);
        CHECK(applied->chord_rests.front()->ticks() == Fraction(1, 4));
        CHECK(session->prepare_commit());
        CHECK(session->commit_prepared());
        CHECK(verify_structure(master).empty());
    }

    // 2. Pickup measure + cross-barline entry (splits cleanly across pickup barline and ties).
    {
        auto doc = blank_bars(2);
        auto pickup = doc->edit(make_batch(engrave::SetPickup{{1, 4}}));
        REQUIRE((pickup && !pickup->rejection));
        MasterScore &master = master_of(*doc);
        auto *session = master.mutation_session();
        session->begin();
        const RhythmRequest req{
            .kind = RhythmRequest::Kind::ENTER,
            .score = &master,
            .track = 0,
            .tick = {0, 1},
            .duration = {{1, 2}},
            .notes = single_note(67),
            .may_cross_barline = true,
        };
        auto plan = plan_rhythm(req);
        REQUIRE(plan, "{}", plan ? "" : plan.error().message.c_str());
        CHECK(plan->crosses_barline);
        CHECK(!plan->measure_local);
        CHECK(plan->slices.size() == 2u);
        CHECK(plan->slices[0].written.value == Fraction(1, 4));
        CHECK(plan->slices[1].written.value == Fraction(1, 4));
        CHECK(plan->total_elapsed.value == Fraction(1, 2));

        // Non-crossing request rejects purely with 0 mutations.
        auto non_cross = req;
        non_cross.may_cross_barline = false;
        CHECK(!plan_rhythm(non_cross));
        CHECK(master.cmd_state().mutation_count == 0u);

        auto applied = apply_rhythm(*plan, *session);
        REQUIRE(applied, "{}", applied ? "" : applied.error().message.c_str());
        CHECK(applied->chord_rests.size() == 2u);
        CHECK(applied->notes.size() == 2u);
        CHECK(applied->notes[0]->tie_for() != nullptr);
        CHECK(applied->notes[0]->tie_for()->end_note() == applied->notes[1]);
        CHECK(session->prepare_commit());
        CHECK(session->commit_prepared());
        CHECK(verify_structure(master).empty());
    }

    // 3. Stretched staff (2:1 stretch): written whole note occupies 1/2 elapsed bar,
    //    and written 3/2 at elapsed 1/2 crosses barline cleanly into bar 1.
    {
        constexpr loia::StrView stretched_xml = R"(<museScore version="4.70"><Score><Division>480</Division>
<Part id="1"><Staff/><Staff/><trackName>Piano</trackName><Instrument id="piano"/></Part>
<Staff id="1">
  <Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig><Rest><durationType>measure</durationType></Rest></voice></Measure>
  <Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>
</Staff>
<Staff id="2">
  <Measure><voice><TimeSig><sigN>8</sigN><sigD>4</sigD><stretchN>2</stretchN><stretchD>1</stretchD></TimeSig><Rest><durationType>measure</durationType><duration>8/4</duration></Rest></voice></Measure>
  <Measure><voice><Rest><durationType>measure</durationType><duration>8/4</duration></Rest></voice></Measure>
</Staff>
</Score></museScore>)";
        auto doc = open_xml(stretched_xml);
        REQUIRE(doc);
        MasterScore &master = master_of(**doc);
        REQUIRE(verify_structure(master).empty());
        auto *session = master.mutation_session();
        session->begin();
        const track_idx_t staff2_track = staff2track(1, 0);
        const RhythmRequest req{
            .kind = RhythmRequest::Kind::ENTER,
            .score = &master,
            .track = staff2_track,
            .tick = {1, 2},
            .duration = {{3, 2}},
            .notes = single_note(62),
        };
        auto plan = plan_rhythm(req);
        REQUIRE(plan, "{}", plan ? "" : plan.error().message.c_str());
        CHECK(plan->crosses_barline);
        CHECK(plan->slices.size() == 2u);
        CHECK(plan->slices[0].written.value == Fraction(1, 1));
        CHECK(plan->slices[0].elapsed.value == Fraction(1, 2));
        CHECK(plan->slices[1].written.value == Fraction(1, 2));
        CHECK(plan->slices[1].elapsed.value == Fraction(1, 4));
        CHECK(plan->total_elapsed.value == Fraction(3, 4));

        auto applied = apply_rhythm(*plan, *session);
        REQUIRE(applied, "{}", applied ? "" : applied.error().message.c_str());
        CHECK(applied->chord_rests.size() == 2u);
        CHECK(applied->chord_rests[0]->ticks() == Fraction(1, 1));
        CHECK(applied->chord_rests[0]->actual_ticks() == Fraction(1, 2));
        CHECK(applied->chord_rests[1]->ticks() == Fraction(1, 2));
        CHECK(applied->chord_rests[1]->actual_ticks() == Fraction(1, 4));
        CHECK(session->prepare_commit());
        CHECK(session->commit_prepared());
        CHECK(verify_structure(master).empty());
    }
}

TEST("RhythmPlan/LinkedCrossBarEntryTiesEachPitchAndPreservesRestEdges") {
    auto doc = blank_bars();
    auto setup = doc->edit(make_batch(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::PartIndex{0})}));
    REQUIRE((setup && !setup->rejection));
    auto &master = master_of(*doc);
    REQUIRE(!master.excerpts().empty());
    auto *part = master.excerpts().front()->excerpt_score();
    auto *session = master.mutation_session();
    session->begin();
    auto plan =
        plan_rhythm({.score = &master, .tick = {3, 4}, .duration = {{7, 8}}, .notes = loia::Vec<NoteVal>::of(NoteVal(67), NoteVal(60))});
    REQUIRE(plan);
    REQUIRE(plan->slices.size() == 2u);
    CHECK(plan->slices[0].pieces.size() == 1u);
    CHECK(plan->slices[1].pieces.size() == 2u);
    auto applied = apply_rhythm(*plan, *session);
    REQUIRE(applied);
    REQUIRE(applied->notes.size() == 6u);
    REQUIRE(applied->created.size() == 9u);
    for (loia::usize i = 0; i < 3; ++i) {
        CHECK(applied->created[i * 3] == applied->chord_rests[i]);
        CHECK(applied->notes[i * 2]->pitch() == 67);
        CHECK(applied->notes[i * 2 + 1]->pitch() == 60);
    }
    REQUIRE(session->prepare_commit());
    REQUIRE(session->commit_prepared());
    for (auto *score : loia::Array<Score *, 2>{&master, part}) {
        auto *first = chord_at(*score, {3, 4});
        auto *second = chord_at(*score, {1, 1});
        auto *third = chord_at(*score, {3, 2});
        REQUIRE((first && second && third));
        CHECK(third->end_tick() == Fraction(13, 8));
        for (int pitch : loia::Array{60, 67}) {
            auto *a = first->find_note(pitch);
            auto *b = second->find_note(pitch);
            auto *c = third->find_note(pitch);
            REQUIRE((a && b && c && a->tie_for() && b->tie_for()));
            CHECK(a->tie_for()->end_note() == b);
            CHECK(b->tie_back() == a->tie_for());
            CHECK(b->tie_for()->end_note() == c);
            CHECK(c->tie_back() == b->tie_for());
            CHECK(!c->tie_for());
        }
        Fraction cursor;
        for (auto *bar : score->measures_view()) {
            for (auto *segment : bar->segments_view(SegmentType::CHORD_REST)) {
                auto *cr = segment->cr(0);
                if (!cr) continue;
                CHECK(cr->tick() == cursor);
                if (cursor < Fraction(3, 4) || cursor >= Fraction(13, 8)) CHECK(cr->is_rest());
                cursor = cr->end_tick();
            }
        }
        CHECK(cursor == Fraction(2, 1));
    }
    CHECK(applied->chord_rests.front()->find_linked_in_score(part) == chord_at(*part, {3, 4}));
    CHECK(verify_structure(master).empty());
}

TEST("RhythmPlan/AppendedMeasureAndInteriorRestEntry") {
    auto doc = blank_bars(1);
    auto &score = master_of(*doc);
    auto *session = score.mutation_session();
    session->begin();
    auto plan = plan_rhythm({.score = &score, .tick = {3, 4}, .duration = {{1, 2}}, .notes = single_note(64)});
    REQUIRE(plan);
    CHECK(plan->appends_measures);
    CHECK(score.end_tick() == Fraction(1, 1));
    auto entered = apply_rhythm(*plan, *session);
    REQUIRE(entered);
    REQUIRE(entered->notes.size() == 2u);
    REQUIRE(entered->notes.front()->tie_for());
    CHECK(entered->notes.front()->tie_for()->end_note() == entered->notes.back());
    CHECK(entered->notes.back()->tick() == Fraction(1, 1));
    auto rest_plan = plan_rhythm({.score = &score, .tick = {1, 8}, .duration = {{1, 4}}});
    REQUIRE(rest_plan);
    auto rests = apply_rhythm(*rest_plan, *session);
    REQUIRE(rests);
    REQUIRE(rests->chord_rests.size() == 1u);
    CHECK(rests->notes.empty());
    CHECK(rests->chord_rests.front()->is_rest());
    CHECK(rests->chord_rests.front()->end_tick() == Fraction(3, 8));
    auto *left = score.find_cr({0, 1}, 0);
    auto *right = score.find_cr({3, 8}, 0);
    REQUIRE((left && left->is_rest() && right && right->is_rest()));
    CHECK(left->end_tick() == Fraction(1, 8));
    REQUIRE(session->prepare_commit());
    REQUIRE(session->commit_prepared());
    CHECK(verify_structure(score).empty());
}

TEST("RhythmPlan/BendDestinationUsesTheFollowingRestAndLeavesItsTail") {
    auto doc = blank_bars(1);
    auto &score = master_of(*doc);
    auto *session = score.mutation_session();
    session->begin();
    auto plan = plan_rhythm({.score = &score, .tick = {0, 1}, .duration = {{1, 8}}, .notes = single_note(60)});
    REQUIRE(plan);
    auto applied = apply_rhythm(*plan, *session);
    REQUIRE(applied);
    auto *rest = score.find_cr({1, 8}, 0);
    REQUIRE((rest && rest->is_rest()));
    auto *end = GuitarBend::create_end_note(applied->notes.front());
    REQUIRE(end);
    CHECK(end->chord() == chord_at(score, {1, 8}));
    CHECK(end->chord()->ticks() == Fraction(1, 8));
    CHECK(end->pitch() == 62);
    auto *tail = score.find_cr({1, 4}, 0);
    REQUIRE((tail && tail->is_rest()));
    REQUIRE(session->prepare_commit());
    REQUIRE(session->commit_prepared());
    CHECK(verify_structure(score).empty());
}

TEST("RhythmPlan/TupletsNestedTupletsAndCompoundShortening") {
    // 1. Tuplet and nested tuplet planning + capacity checks.
    {
        auto doc = blank_bars(1);
        const auto pos0 = engrave::RelativePosition{engrave::MeasureIndex{0}, 0, 0, {0, 1}};
        auto setup = doc->edit(make_batch(engrave::EnterNotes{pos0, {1, 2}, loia::Vec<engrave::Pitch>::of(engrave::Pitch{60})},
                                          engrave::AddTuplet{engrave::ElementAt{.at = pos0}, engrave::ElementAt{.at = pos0}, 3, 2},
                                          engrave::AddTuplet{engrave::ElementAt{.at = pos0}, engrave::ElementAt{.at = pos0}, 3, 2}));
        REQUIRE((setup && !setup->rejection));

        MasterScore &master = master_of(*doc);
        ChordRest *nested_cr = master.find_cr({0, 1}, 0);
        REQUIRE((nested_cr && nested_cr->tuplet() && nested_cr->tuplet()->tuplet()));
        const Tuplet *inner = nested_cr->tuplet();
        const Staff &staff = *master.staff(0);

        // Nested 3:2 inside 3:2 -> combined ratio 9:4. Written 1/8 takes elapsed (1/8) / (9/4) = 1/18.
        const auto nested_elapsed = elapsed_duration(WrittenDuration{{1, 8}}, inner, staff, {0, 1});
        CHECK(nested_elapsed.value == Fraction(1, 18));
        const auto nested_written = written_duration_from_elapsed(nested_elapsed, inner, staff, {0, 1});
        REQUIRE(nested_written.has_value());
        CHECK(nested_written->value == Fraction(1, 8));

        // Entering written 1/8 at tick 0 fits inside the inner triplet (which holds 3 * 1/8 = 3/8 written).
        auto *session = master.mutation_session();
        session->begin();
        auto plan_fit = plan_rhythm(RhythmRequest{
            .kind = RhythmRequest::Kind::ENTER,
            .score = &master,
            .track = 0,
            .tick = {0, 1},
            .duration = {{1, 8}},
            .notes = single_note(64),
        });
        REQUIRE(plan_fit, "{}", plan_fit ? "" : plan_fit.error().message.c_str());
        CHECK(!plan_fit->measure_local); // inside tuplet
        CHECK(plan_fit->total_elapsed.value == Fraction(1, 18));

        // Overflowing the nested tuplet (written 1/2 > 3/8) rejects purely with 0 mutations.
        auto plan_overflow = plan_rhythm(RhythmRequest{
            .kind = RhythmRequest::Kind::ENTER,
            .score = &master,
            .track = 0,
            .tick = {0, 1},
            .duration = {{1, 2}},
            .notes = single_note(64),
        });
        REQUIRE(!plan_overflow);
        CHECK(plan_overflow.error().code == engrave::ErrorCode::EDIT_REJECTED);
        CHECK(master.cmd_state().mutation_count == 0u);

        auto applied = apply_rhythm(*plan_fit, *session);
        REQUIRE(applied, "{}", applied ? "" : applied.error().message.c_str());
        CHECK(applied->chord_rests.size() == 1u);
        CHECK(applied->chord_rests[0]->ticks() == Fraction(1, 8));
        CHECK(applied->chord_rests[0]->actual_ticks() == Fraction(1, 18));
        CHECK(applied->chord_rests[0]->tuplet() == inner);
        auto split = plan_rhythm({.score = &master, .tick = {1, 18}, .duration = {{1, 16}}, .notes = single_note(65)});
        REQUIRE(split);
        auto entered = apply_rhythm(*split, *session);
        REQUIRE(entered);
        auto *piece = entered->chord_rests.front();
        CHECK(piece->tuplet() == inner);
        CHECK(piece->end_tick() == Fraction(1, 12));
        auto *tail = master.find_cr({1, 12}, 0);
        REQUIRE((tail && tail->is_rest()));
        CHECK(tail->tuplet() == inner);
        CHECK(tail->ticks() == Fraction(1, 16));
        CHECK(session->prepare_commit());
        CHECK(session->commit_prepared());
        CHECK(verify_structure(master).empty());
    }

    // 2. Compound shortening (1/1 whole chord -> 5/8 tied half+eighth + 3/8 rest).
    {
        auto doc = blank_bars(1);
        auto setup = doc->edit(make_batch(engrave::EnterNotes{
            engrave::RelativePosition{engrave::MeasureIndex{0}, 0, 0, {0, 1}},
            {1, 1},
            loia::Vec<engrave::Pitch>::of(engrave::Pitch{60}),
        }));
        REQUIRE((setup && !setup->rejection));

        MasterScore &master = master_of(*doc);
        Chord *whole = chord_at(master, {0, 1}, 0);
        REQUIRE(whole != nullptr);
        auto *session = master.mutation_session();
        session->begin();
        auto plan = plan_rhythm(RhythmRequest{
            .kind = RhythmRequest::Kind::RESIZE,
            .score = &master,
            .track = 0,
            .tick = {0, 1},
            .duration = {{5, 8}},
            .source = whole,
        });
        REQUIRE(plan, "{}", plan ? "" : plan.error().message.c_str());
        CHECK(plan->measure_local);
        CHECK(plan->total_elapsed.value == Fraction(5, 8));

        auto applied = apply_rhythm(*plan, *session);
        REQUIRE(applied, "{}", applied ? "" : applied.error().message.c_str());
        CHECK(applied->chord_rests.size() == 2u);
        CHECK(applied->chord_rests[0]->ticks() == Fraction(1, 2));
        CHECK(applied->chord_rests[1]->ticks() == Fraction(1, 8));
        CHECK(session->prepare_commit());
        CHECK(session->commit_prepared());
        CHECK(verify_structure(master).empty());
    }
}

TEST("RhythmPlan/GracePoliciesAndPrefixZeroMutationGuarantee") {
    const auto make_graced_doc = []() -> loia::Box<engrave::Document> {
        auto doc = blank_bars(2);
        const auto pos0 = engrave::RelativePosition{engrave::MeasureIndex{0}, 0, 0, {0, 1}};
        auto setup = doc->edit(make_batch(
            engrave::EnterNotes{pos0, {1, 4}, loia::Vec<engrave::Pitch>::of(engrave::Pitch{60})},
            engrave::AddGraceChord{
                engrave::ElementAt{.at = pos0},
                engrave::GraceEntry{engrave::GraceKind::Acciaccatura, {1, 8}, loia::Vec<engrave::Pitch>::of(engrave::Pitch{62})}}));
        if (!setup || setup->rejection) loia::panic("make_graced_doc setup failed");
        return doc;
    };

    // 1. GracePolicy::KEEP_ON_SUCCESSOR preserves grace notes on replacement chord.
    {
        auto doc = make_graced_doc();
        MasterScore &master = master_of(*doc);
        auto *session = master.mutation_session();
        session->begin();
        auto plan = plan_rhythm(RhythmRequest{
            .kind = RhythmRequest::Kind::ENTER,
            .score = &master,
            .track = 0,
            .tick = {0, 1},
            .duration = {{1, 4}},
            .notes = single_note(65),
            .graces = GracePolicy::KEEP_ON_SUCCESSOR,
        });
        REQUIRE(plan);
        auto applied = apply_rhythm(*plan, *session);
        REQUIRE(applied);
        CHECK(session->prepare_commit());
        CHECK(session->commit_prepared());
        Chord *replaced = chord_at(master, {0, 1}, 0);
        REQUIRE(replaced != nullptr);
        CHECK(replaced->up_note()->pitch() == 65);
        CHECK(replaced->grace_notes().size() == 1u);
    }

    // 2. GracePolicy::REPLACE drops existing grace notes.
    {
        auto doc = make_graced_doc();
        MasterScore &master = master_of(*doc);
        auto *session = master.mutation_session();
        session->begin();
        auto plan = plan_rhythm(RhythmRequest{
            .kind = RhythmRequest::Kind::ENTER,
            .score = &master,
            .track = 0,
            .tick = {0, 1},
            .duration = {{1, 4}},
            .notes = single_note(65),
            .graces = GracePolicy::REPLACE,
        });
        REQUIRE(plan);
        auto applied = apply_rhythm(*plan, *session);
        REQUIRE(applied);
        CHECK(session->prepare_commit());
        CHECK(session->commit_prepared());
        Chord *replaced = chord_at(master, {0, 1}, 0);
        REQUIRE(replaced != nullptr);
        CHECK(replaced->up_note()->pitch() == 65);
        CHECK(replaced->grace_notes().empty());
    }

    // 3. GracePolicy::REJECT_IF_PRESENT rejects purely with 0 mutations.
    {
        auto doc = make_graced_doc();
        MasterScore &master = master_of(*doc);
        auto *session = master.mutation_session();
        session->begin();
        auto plan = plan_rhythm(RhythmRequest{
            .kind = RhythmRequest::Kind::ENTER,
            .score = &master,
            .track = 0,
            .tick = {0, 1},
            .duration = {{1, 4}},
            .notes = single_note(65),
            .graces = GracePolicy::REJECT_IF_PRESENT,
        });
        REQUIRE(!plan);
        CHECK(plan.error().code == engrave::ErrorCode::EDIT_REJECTED);
        CHECK(master.cmd_state().mutation_count == 0u);
        session->end(true);
        Chord *kept = chord_at(master, {0, 1}, 0);
        REQUIRE(kept != nullptr);
        CHECK(kept->up_note()->pitch() == 60);
        CHECK(kept->grace_notes().size() == 1u);
    }

    // 4. Prefix-mode zero-mutation guarantee when planner rejects op 1 (e.g. unsplittable offset or tuplet crossing):
    //    op 0 commits cleanly, document is NOT poisoned, revision advances by 1.
    {
        auto doc = blank_bars(2);
        const auto rev = doc->revision();
        const auto pos0 = engrave::RelativePosition{engrave::MeasureIndex{0}, 0, 0, {0, 1}};
        // Offset 1/3 inside a full-measure rest cannot split into ordinary notated rests.
        const auto bad_pos = engrave::RelativePosition{engrave::MeasureIndex{1}, 0, 0, {1, 3}};
        auto res = doc->edit(make_batch(engrave::EnterNotes{pos0, {1, 4}, loia::Vec<engrave::Pitch>::of(engrave::Pitch{60})},
                                        engrave::EnterNotes{bad_pos, {1, 4}, loia::Vec<engrave::Pitch>::of(engrave::Pitch{64})}),
                             {.mode = engrave::EditMode::Prefix});
        REQUIRE((res && res->rejection));
        CHECK(res->rejection->op_index == 1u);
        CHECK(!res->rejection->error.poisoned);
        CHECK(res->applied == 1u);
        CHECK(doc->revision() == rev + 1u);
        CHECK(chord_at(master_of(*doc), {0, 1}, 0) != nullptr);
        CHECK(verify_structure(master_of(*doc)).empty());
    }
}

TEST("NormalizationSplit/MidBatchLyricMelismaAndHyphenSurviveUntilTargetChordCreated") {
    // 1. Single batch: enter chord at beat 0, attach BEGIN lyric with timed melisma 1/4
    //    (while beat 1 is STILL a rest!), then EnterNotes creates the target chord at beat 1.
    //    Mid-batch prepare_semantics() runs derive_state() only (no destructive lyric repair),
    //    so commit-time repair sees the target chord and preserves BOTH SYLLABIC=BEGIN and melisma=1/4.
    {
        auto doc = blank_bars(1);
        const auto beat0 = engrave::RelativePosition{engrave::MeasureIndex{0}, 0, 0, {0, 1}};
        const auto beat1 = engrave::RelativePosition{engrave::MeasureIndex{0}, 0, 0, {1, 4}};
        auto res = doc->edit(make_batch(
            engrave::EnterNotes{beat0, {1, 4}, loia::Vec<engrave::Pitch>::of(engrave::Pitch{60})},
            engrave::AddText{.at = beat0,
                             .style = "lyric",
                             .text = "glo",
                             .lyric = engrave::LyricOptions{.verse = 0, .syllabic = "begin", .melisma = engrave::Fraction{1, 4}}},
            engrave::EnterNotes{beat1, {1, 4}, loia::Vec<engrave::Pitch>::of(engrave::Pitch{62})}));
        REQUIRE(res, "{}", res ? "" : res.error().message.c_str());
        REQUIRE(!res->rejection, "{}", res->rejection ? res->rejection->error.message.c_str() : "");

        MasterScore &master = master_of(*doc);
        Chord *c0 = chord_at(master, {0, 1}, 0);
        Chord *c1 = chord_at(master, {1, 4}, 0);
        REQUIRE((c0 && c1));
        REQUIRE(c0->lyrics().size() == 1u);
        const Lyrics *lyr = c0->lyrics().front();
        CHECK(lyr->plain_text() == "glo");
        CHECK(lyr->syllabic() == LyricsSyllabic::BEGIN);
        CHECK(lyr->ticks() == Fraction(1, 4));
        CHECK(!master.normalize_state.dirty());
        CHECK(!master.normalize_state.repair_dirty());
        CHECK(verify_structure(master).empty());
    }

    // 2. Single batch where lyric melisma starts on a half chord (1/2) with melisma 1/4
    //    (temporarily shorter than actual_ticks!), followed by SetDuration shortening beat 0 to 1/4
    //    and EnterNotes creating the target chord at 1/4.
    //    Mid-batch derive_state() must NOT invoke Lyrics::remove_invalid_segments() before SetDuration + EnterNotes run!
    {
        auto doc = blank_bars(1);
        const auto beat0 = engrave::RelativePosition{engrave::MeasureIndex{0}, 0, 0, {0, 1}};
        const auto beat1 = engrave::RelativePosition{engrave::MeasureIndex{0}, 0, 0, {1, 4}};
        auto res = doc->edit(make_batch(
            engrave::EnterNotes{beat0, {1, 2}, loia::Vec<engrave::Pitch>::of(engrave::Pitch{60})},
            engrave::AddText{.at = beat0,
                             .style = "lyric",
                             .text = "hal",
                             .lyric = engrave::LyricOptions{.verse = 0, .syllabic = "begin", .melisma = engrave::Fraction{1, 4}}},
            engrave::SetDuration{engrave::ElementAt{.at = beat0}, {1, 4}},
            engrave::EnterNotes{beat1, {1, 4}, loia::Vec<engrave::Pitch>::of(engrave::Pitch{64})}));
        REQUIRE(res, "{}", res ? "" : res.error().message.c_str());
        REQUIRE(!res->rejection, "{}", res->rejection ? res->rejection->error.message.c_str() : "");

        MasterScore &master = master_of(*doc);
        Chord *c0 = chord_at(master, {0, 1}, 0);
        Chord *c1 = chord_at(master, {1, 4}, 0);
        REQUIRE((c0 && c1));
        REQUIRE(c0->lyrics().size() == 1u);
        const Lyrics *lyr = c0->lyrics().front();
        CHECK(lyr->plain_text() == "hal");
        CHECK(lyr->syllabic() == LyricsSyllabic::BEGIN);
        CHECK(lyr->ticks() == Fraction(1, 4));
        CHECK(verify_structure(master).empty());
    }

    // 3. Commit-time repair STILL cleans up an orphaned melisma when no target chord is ever created.
    {
        auto doc = blank_bars(1);
        const auto beat0 = engrave::RelativePosition{engrave::MeasureIndex{0}, 0, 0, {0, 1}};
        auto res = doc->edit(make_batch(
            engrave::EnterNotes{beat0, {1, 4}, loia::Vec<engrave::Pitch>::of(engrave::Pitch{60})},
            engrave::AddText{.at = beat0,
                             .style = "lyric",
                             .text = "orphan",
                             .lyric = engrave::LyricOptions{.verse = 0, .syllabic = "single", .melisma = engrave::Fraction{1, 4}}}));
        REQUIRE((res && !res->rejection));
        Chord *c0 = chord_at(master_of(*doc), {0, 1}, 0);
        REQUIRE((c0 && c0->lyrics().size() == 1u));
        CHECK(c0->lyrics().front()->ticks() == Fraction(0, 1));
    }
}

TEST("RhythmPlan/ReplaceGracesAcrossBarline") {
    auto doc = blank_bars();
    const auto second = engrave::RelativePosition{engrave::MeasureIndex{1}, 0, 0, {0, 1}};
    auto setup = doc->edit(
        make_batch(engrave::EnterNotes{second, {1, 4}, loia::Vec<engrave::Pitch>::of(engrave::Pitch{60})},
                   engrave::AddGraceChord{
                       engrave::ElementAt{.at = second},
                       engrave::GraceEntry{engrave::GraceKind::Acciaccatura, {1, 8}, loia::Vec<engrave::Pitch>::of(engrave::Pitch{62})}}));
    REQUIRE((setup && !setup->rejection));
    auto &score = master_of(*doc);
    REQUIRE(!chord_at(score, {1, 1})->grace_notes().empty());
    auto result = doc->edit(make_batch(engrave::EnterNotes{.at = engrave::RelativePosition{engrave::MeasureIndex{0}, 0, 0, {3, 4}},
                                                           .duration = {1, 2},
                                                           .pitches = loia::Vec<engrave::Pitch>::of(engrave::Pitch{65}),
                                                           .replace_graces = true}));
    REQUIRE((result && !result->rejection));
    auto *continuation = chord_at(score, {1, 1});
    REQUIRE(continuation);
    CHECK(continuation->up_note()->tie_back());
    CHECK(continuation->grace_notes().empty());
}

TEST("RhythmPlan/InteriorRestSplitReportsDot") {
    auto doc = open_xml(piano_xml("<Measure><voice><Rest><dots>1</dots><durationType>half</durationType></Rest>"
                                  "<Rest><durationType>quarter</durationType></Rest></voice></Measure>"));
    REQUIRE(doc);
    auto &score = master_of(**doc);
    auto *rest = score.find_cr({0, 1}, 0);
    REQUIRE(set_authored(score, ChildOverride{rest->source_handle(), {AuthoredChildRole::DOT}}, Pid::VISIBLE, false));
    const auto id = handles_test::engine_id(*rest);
    auto result = (*doc)->edit(make_batch(engrave::EnterNotes{
        engrave::RelativePosition{engrave::MeasureIndex{0}, 0, 0, {1, 4}}, {1, 4}, loia::Vec<engrave::Pitch>::of(engrave::Pitch{65})}));
    REQUIRE((result && !result->rejection));
    REQUIRE(result->dropped_overrides.size() == 1u);
    const auto &drop = result->dropped_overrides.front();
    CHECK(drop.owner == id);
    CHECK(drop.role == loia::u32(AuthoredChildRole::DOT));
    CHECK(drop.property == loia::i32(Pid::VISIBLE));
}

TEST("RhythmPlan/LinkedOverridesFollowEachSuccessor") {
    auto doc = blank_bars();
    const auto enter = [](int pitch) {
        return engrave::EnterNotes{engrave::RelativePosition{engrave::MeasureIndex{0}, 0, 0, {0, 1}},
                                   {1, 4},
                                   loia::Vec<engrave::Pitch>::of(engrave::Pitch{pitch})};
    };
    const auto setup = doc->edit(make_batch(enter(60), engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(engrave::PartIndex{0})}));
    REQUIRE((setup && !setup->rejection));
    auto &score = master_of(*doc);
    REQUIRE(!score.excerpts().empty());
    auto &part = *score.excerpts().front()->excerpt_score();
    const AuthoredChildKey stem{AuthoredChildRole::STEM};
    REQUIRE(set_authored(score, ChildOverride{chord_at(score, {0, 1})->source_handle(), stem}, Pid::VISIBLE, false));
    REQUIRE(set_authored(part, ChildOverride{chord_at(part, {0, 1})->source_handle(), stem}, Pid::COLOR, Color(17, 30, 45)));
    auto result = doc->edit(make_batch(enter(64)));
    REQUIRE((result && !result->rejection));
    auto *master_chord = chord_at(score, {0, 1});
    auto *part_chord = chord_at(part, {0, 1});
    REQUIRE((master_chord && part_chord));
    CHECK(master_chord->authored_overrides.find(stem, Pid::VISIBLE));
    CHECK(!master_chord->authored_overrides.find(stem, Pid::COLOR));
    CHECK(part_chord->authored_overrides.find(stem, Pid::VISIBLE));
    const auto *color = part_chord->authored_overrides.find(stem, Pid::COLOR);
    REQUIRE(color);
    CHECK(color->value.value<Color>() == Color(17, 30, 45));
}

TEST("RhythmPlan/AttachmentPoliciesOnAuthoredRest") {
    const auto make_lyric_rest_doc = []() -> loia::Box<engrave::Document> {
        auto doc = open_xml(piano_xml("<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>"
                                      "<Rest><durationType>measure</durationType><duration>4/4</duration><Lyrics><text>hold</text></"
                                      "Lyrics></Rest></voice></Measure>"));
        if (!doc) loia::panic("make_lyric_rest_doc failed");
        return loia::move(*doc);
    };

    // 1. REJECT rejects purely with 0 mutations.
    {
        auto doc = make_lyric_rest_doc();
        MasterScore &master = master_of(*doc);
        auto *session = master.mutation_session();
        session->begin();
        auto plan = plan_rhythm(RhythmRequest{
            .kind = RhythmRequest::Kind::ENTER,
            .score = &master,
            .track = 0,
            .tick = {0, 1},
            .duration = {{1, 4}},
            .notes = single_note(60),
            .attachments = AttachmentPolicy::REJECT,
        });
        REQUIRE(!plan);
        CHECK(master.cmd_state().mutation_count == 0u);
        session->end(true);
    }

    // 2. DROP_REPORTED emits warning and drops the lyric from the replaced rest.
    {
        auto doc = make_lyric_rest_doc();
        MasterScore &master = master_of(*doc);
        auto *session = master.mutation_session();
        session->begin();
        auto plan = plan_rhythm(RhythmRequest{
            .kind = RhythmRequest::Kind::ENTER,
            .score = &master,
            .track = 0,
            .tick = {0, 1},
            .duration = {{1, 4}},
            .notes = single_note(60),
            .attachments = AttachmentPolicy::DROP_REPORTED,
        });
        REQUIRE(plan);
        CHECK(!plan->warnings.empty());
        auto applied = apply_rhythm(*plan, *session);
        REQUIRE(applied);
        CHECK(!applied->warnings.empty());
        CHECK(session->prepare_commit());
        CHECK(session->commit_prepared());
        Chord *c0 = chord_at(master, {0, 1}, 0);
        REQUIRE(c0 != nullptr);
        CHECK(c0->lyrics().empty());
        CHECK(verify_structure(master).empty());
    }

    // 3. CARRY_COMPATIBLE carries compatible lyric onto the entered chord.
    {
        auto doc = make_lyric_rest_doc();
        MasterScore &master = master_of(*doc);
        auto *session = master.mutation_session();
        session->begin();
        auto plan = plan_rhythm(RhythmRequest{
            .kind = RhythmRequest::Kind::ENTER,
            .score = &master,
            .track = 0,
            .tick = {0, 1},
            .duration = {{1, 4}},
            .notes = single_note(60),
            .attachments = AttachmentPolicy::CARRY_COMPATIBLE,
        });
        REQUIRE(plan);
        auto applied = apply_rhythm(*plan, *session);
        REQUIRE(applied);
        CHECK(session->prepare_commit());
        CHECK(session->commit_prepared());
        Chord *c0 = chord_at(master, {0, 1}, 0);
        REQUIRE(c0 != nullptr);
        REQUIRE(c0->lyrics().size() == 1u);
        CHECK(c0->lyrics().front()->plain_text() == "hold");
        CHECK(verify_structure(master).empty());
    }

    // 4. CARRY_COMPATIBLE rejects an interior lyric-bearing rest rather than dropping it silently.
    {
        auto doc = open_xml(piano_xml("<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>"
                                      "<Rest><durationType>quarter</durationType></Rest>"
                                      "<Rest><durationType>quarter</durationType><Lyrics><text>inner</text></Lyrics></Rest>"
                                      "<Rest><durationType>half</durationType></Rest></voice></Measure>"));
        REQUIRE(doc);
        MasterScore &master = master_of(**doc);
        auto *session = master.mutation_session();
        session->begin();
        auto plan = plan_rhythm(RhythmRequest{
            .kind = RhythmRequest::Kind::ENTER,
            .score = &master,
            .track = 0,
            .tick = {0, 1},
            .duration = {{1, 2}},
            .notes = single_note(60),
            .attachments = AttachmentPolicy::CARRY_COMPATIBLE,
        });
        REQUIRE(!plan);
        CHECK(master.cmd_state().mutation_count == 0u);
        session->end(true);
        const auto *interior = master.find_cr({1, 4}, 0);
        REQUIRE((interior && interior->is_rest() && interior->lyrics().size() == 1u));
        CHECK(interior->lyrics().front()->plain_text() == "inner");
    }
}

namespace {

void check_rhythm_cache(MasterScore &master) {
    loia::HashMap<loia::String, loia::u64> expected;
    for (const auto &v : verify_structure(master)) ++expected[v.key];
    const auto &cache = master.rhythm_baseline;
    CHECK(cache.document_epoch == master.document_epoch);
    REQUIRE(cache.multiplicity.size() == expected.size());
    for (const auto &[key, count] : expected) {
        const auto found = cache.multiplicity.find(key);
        REQUIRE(found != cache.multiplicity.end());
        CHECK(found->second == count);
    }
}

// Use the original full before/after acceptance predicate, including diagnostic order.
void check_rhythm_edit(MasterScore &master, loia::FnRef<void()> change, bool accepted, bool marked = true) {
    auto *session = master.mutation_session();
    const auto before = verify_structure(master);
    session->begin();
    check_rhythm_cache(master);
    change();
    if (marked) ++master.cmd_state().mutation_count;
    const auto result = session->prepare_commit();
    loia::String failure;
    for (const auto &v : verify_structure(master)) {
        if (loia::any_of(before.begin(), before.end(), [&](const auto &old) noexcept { return old.key == v.key; })) continue;
        failure = loia::format("measure rhythm integrity violation: {}", v.message);
        break;
    }
    CHECK(bool(result) == accepted);
    CHECK(bool(result) == (!marked || failure.empty()));
    if (!result) {
        CHECK(result.error() == failure);
        session->end(true);
        CHECK(master.rhythm_baseline.document_epoch != master.document_epoch);
        return;
    }
    REQUIRE(session->commit_prepared());
    check_rhythm_cache(master);
}

} // namespace

TEST("IncrementalVerify/DuplicateKeysMoveRepairReplaceAndFailedPrefix") {
    auto doc = blank_bars(6);
    auto &master = master_of(*doc);
    auto *first = master.first_measure();
    auto *second = first->next_measure();
    auto *a = first->first(SegmentType::CHORD_REST)->element(0);
    auto *b = second->first(SegmentType::CHORD_REST)->element(0);
    second->set_tick(first->tick());
    to_chord_rest(a)->set_ticks({1, 2});
    to_chord_rest(b)->set_ticks({1, 2});
    check_rhythm_edit(master, [&] { to_chord_rest(a)->set_ticks({1, 1}); }, true);
    const auto rows = master.normalize_tracking.stats.rhythm_rows;
    check_rhythm_edit(
        master,
        [&] {
            to_chord_rest(a)->set_ticks({1, 2});
            to_chord_rest(b)->set_ticks({1, 1});
        },
        true);
    CHECK(master.normalize_tracking.stats.rhythm_rows == rows + 2);
    // Repair A and introduce B with the same number of defects.
    check_rhythm_edit(
        master,
        [&] {
            to_chord_rest(a)->set_ticks({1, 1});
            to_chord_rest(b)->set_ticks({1, 4});
        },
        false);
    check_rhythm_edit(master, [&] { to_chord_rest(b)->set_ticks({1, 1}); }, true);
    // A direct write between sessions invalidates even a clean, empty baseline.
    to_chord_rest(a)->set_ticks({1, 2});
    CHECK(master.rhythm_baseline.document_epoch != master.document_epoch);
    check_rhythm_edit(master, [&] { to_chord_rest(a)->set_ticks({1, 1}); }, true);
}

TEST("IncrementalVerify/MissingVoiceZeroStretchAndLateWrite") {
    auto doc = blank_bars(4);
    auto &master = master_of(*doc);
    auto *seg = master.first_measure()->first(SegmentType::CHORD_REST);
    auto *rest = to_chord_rest(seg->element(0));
    check_rhythm_edit(master, [&] { seg->set_element(0, nullptr); }, false);
    check_rhythm_edit(master, [&] { seg->set_element(0, rest); }, true);
    auto *sig = master.staff(0)->time_sig({0, 1});
    REQUIRE(sig);
    check_rhythm_edit(master, [&] { sig->set_stretch({2, 1}); }, false);
    check_rhythm_edit(master, [&] { sig->set_stretch({1, 1}); }, true);
    check_rhythm_edit(master, [&] { rest->set_ticks({1, 2}); }, true, false);
    auto *session = master.mutation_session();
    session->begin();
    ++master.cmd_state().mutation_count;
    rest->set_ticks({1, 1});
    REQUIRE(session->prepare_commit());
    rest->set_ticks({1, 4});
    CHECK(!session->commit_prepared());
    session->end(true);
    check_rhythm_edit(master, [&] { rest->set_ticks({1, 1}); }, true);
}

TEST("IncrementalVerify/MalformedNestedTupletExternalReadersAndRollback") {
    auto doc = blank_bars(5);
    auto &master = master_of(*doc);
    auto *bar = master.first_measure();
    auto *a = to_chord_rest(bar->first(SegmentType::CHORD_REST)->element(0));
    auto *b = to_chord_rest(bar->next_measure()->first(SegmentType::CHORD_REST)->element(0));
    auto *outer = Factory::create_tuplet(bar);
    auto *inner = Factory::create_tuplet(bar);
    for (auto *t : {outer, inner}) {
        t->set_track(0);
        t->set_tick({0, 1});
        t->set_ticks({1, 1});
        t->set_ratio({3, 2});
    }
    outer->add(inner);
    inner->add(a);
    inner->add(b);
    normalize_document(master);
    master.begin_transaction();
    auto *session = master.mutation_session();
    session->begin();
    check_rhythm_cache(master);
    const auto rows = master.normalize_tracking.stats.rhythm_rows;
    b->set_ticks({1, 2});
    REQUIRE(session->prepare_commit());
    CHECK(master.normalize_tracking.stats.rhythm_rows == rows + 2);
    master.finish_transaction(false);
    CHECK(master.rhythm_baseline.document_epoch != master.document_epoch);
    session->begin();
    check_rhythm_cache(master);
    session->end(false);
}

TEST("IncrementalVerify/MeasureSpliceRechecksOldAndNewPredecessors") {
    auto doc = blank_bars(7);
    auto &master = master_of(*doc);
    auto *moved = master.first_measure()->next_measure();
    auto *original_next = moved->next_measure();
    auto *new_next = original_next->next_measure()->next_measure();
    auto *bars = master.measures();
    auto move_before = [&](Measure *dest) {
        bars->remove(moved);
        bars->insert_before(dest, moved);
    };
    // Keep the noncontiguous move via the zero-mutation guard, then repair
    // the three affected rows without carrying any orphaned contiguity keys.
    check_rhythm_edit(master, [&] { move_before(new_next); }, true, false);
    CHECK(master.rhythm_baseline.nonempty.size() == 3);
    const auto rows = master.normalize_tracking.stats.rhythm_rows;
    check_rhythm_edit(master, [&] { move_before(original_next); }, true);
    CHECK(master.normalize_tracking.stats.rhythm_rows == rows + 3);
    CHECK(master.rhythm_baseline.nonempty.empty());
    check_rhythm_edit(master, [&] { bars->remove(moved); }, false);
    check_rhythm_edit(master, [&] { bars->insert_before(original_next, moved); }, true);
}

TEST("RhythmPlan/CrossBarRestTargetLeavesUncoveredContinuationAsRest") {
    auto doc = blank_bars(2);
    auto &master = master_of(*doc);
    // Bar 2 starts with a half-note G4; bar 1 is a whole-measure rest.
    {
        auto plan = plan_rhythm({.score = &master,
                                 .track = 0,
                                 .tick = Fraction(1, 1),
                                 .duration = {Fraction(1, 2)},
                                 .notes = loia::Vec<NoteVal>::of(NoteVal(67))});
        REQUIRE(plan);
        auto *session = master.mutation_session();
        session->run([&] { REQUIRE(apply_rhythm(*plan, *session)); });
    }
    // Enter a half-note C4 at beat 4 of bar 1 crossing into beat 1 of bar 2.
    {
        auto plan = plan_rhythm({.score = &master,
                                 .track = 0,
                                 .tick = Fraction(3, 4),
                                 .duration = {Fraction(1, 2)},
                                 .notes = loia::Vec<NoteVal>::of(NoteVal(60)),
                                 .may_cross_barline = true});
        REQUIRE(plan);
        auto *session = master.mutation_session();
        session->run([&] { REQUIRE(apply_rhythm(*plan, *session)); });
    }
    auto *bar2 = master.first_measure()->next_measure();
    REQUIRE(bar2);
    auto *beat2_seg = bar2->find_segment(SegmentType::CHORD_REST, Fraction(5, 4));
    REQUIRE(beat2_seg);
    auto *tail = beat2_seg->element(0);
    REQUIRE(tail);
    CHECK(tail->is_rest());
}

TEST("RhythmPlan/GuitarBendTiedDestinationAnchorsFrontAndTransposesAllPieces") {
    auto doc = blank_bars(2);
    auto &master = master_of(*doc);
    // Enter a whole-note C4 in bar 1, then set bar 2 to 5/8 so a whole-note bend destination splits into 1/2 + 1/8.
    auto *bar2 = master.first_measure()->next_measure();
    REQUIRE(bar2);
    {
        auto *session = master.mutation_session();
        session->run([&] {
            auto plan = plan_rhythm({.score = &master,
                                     .track = 0,
                                     .tick = Fraction(0, 1),
                                     .duration = {Fraction(1, 1)},
                                     .notes = loia::Vec<NoteVal>::of(NoteVal(60))});
            REQUIRE(plan);
            REQUIRE(apply_rhythm(*plan, *session));
            mutate_measure_timesig(*bar2, Fraction(5, 8));
            mutate_measure_ticks(*bar2, Fraction(5, 8));
            auto *r = to_rest(bar2->first(SegmentType::CHORD_REST)->element(0));
            REQUIRE(r);
            r->set_ticks(Fraction(5, 8));
            r->set_duration_type(DurationType::V_MEASURE);
        });
    }
    auto *start_chord = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    REQUIRE(start_chord);
    Note *end_note = GuitarBend::create_end_note(start_chord->notes().front(), GuitarBendType::BEND);
    REQUIRE(end_note);
    CHECK(end_note->tick() == bar2->tick());
    CHECK(end_note->pitch() == 62);
    REQUIRE(end_note->tie_for());
    REQUIRE(end_note->tie_for()->end_note());
    CHECK(end_note->tie_for()->end_note()->pitch() == 62);
}
