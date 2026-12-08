#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "engraving/dom/articulation.h"
#include "engraving/dom/box.h"
#include "engraving/dom/keysig.h"
#include "engraving/engravingproject.h"
#include "engraving/infrastructure/domchildren.h"
#include "global/slab_pool.h"
#include "read_test_fixture.h"

using namespace read_test;

namespace {
struct alignas(8) SlabValue {
    std::size_t value;
};

#if defined(__cpp_exceptions)
struct alignas(8) ThrowingSlabValue {
    explicit ThrowingSlabValue(bool fail) {
        if (fail) throw std::runtime_error("slot construction failed");
    }
};
#endif

struct ReentrantSlabValue;
using ReentrantSlabPool = muse::SlabPool<ReentrantSlabValue, int, 16>;

struct ReentrantSlabState {
    ReentrantSlabPool *pool;
    int owner = 0;
    unsigned destroyed = 0;
    std::uint32_t first_spawned_slot = 0;
};

struct ReentrantSlabValue {
    ReentrantSlabState *state;
    bool spawn;

    ~ReentrantSlabValue() {
        ++state->destroyed;
        if (!spawn) return;
        state->first_spawned_slot = state->pool->emplace(&state->owner, state, false).first;
        for (int i = 1; i < 256; ++i) state->pool->emplace(&state->owner, state, false);
    }
};
} // namespace

TEST(LayoutDataSlabPool, GrowthKeepsPayloadsStableAndVisitsOnlyLiveSlots) {
    std::array<std::size_t, 300> owners{};
    std::array<SlabValue *, owners.size()> payloads{};
    muse::SlabPool<SlabValue, std::size_t, 64> pool;
    for (std::size_t i = 0; i < owners.size(); ++i) {
        owners[i] = i;
        const auto [slot, data] = pool.emplace(&owners[i]);
        ASSERT_EQ(slot, i);
        EXPECT_EQ(data->value, 0u);
        data->value = i + 1000;
        payloads[i] = data;
    }
    EXPECT_EQ(pool.live_count(), owners.size());

    auto *dying = pool.detach(0);
    EXPECT_EQ(dying, payloads[0]);
    EXPECT_EQ(pool.live_count(), owners.size() - 1);
    EXPECT_FALSE(pool.release_all_chunks());
    auto [fresh_slot, fresh] = pool.emplace(&owners[0], 1000u);
    EXPECT_EQ(fresh_slot, owners.size());
    EXPECT_NE(fresh, dying);
    pool.finish_destroy(0, dying);
    auto [reused_slot, reused] = pool.emplace(&owners[0], 1000u);
    EXPECT_EQ(reused_slot, 0u);
    EXPECT_EQ(reused, payloads[0]);
    pool.finish_destroy(fresh_slot, pool.detach(fresh_slot));

    std::size_t visited = 0;
    pool.for_each_live([&](std::size_t &owner, SlabValue &data) {
        ASSERT_LT(owner, owners.size());
        EXPECT_EQ(&owner, &owners[owner]);
        EXPECT_EQ(&data, payloads[owner]);
        EXPECT_EQ(data.value, owner + 1000);
        ++visited;
    });
    EXPECT_EQ(visited, owners.size());
    for (std::uint32_t slot = 0; slot < owners.size(); ++slot) pool.finish_destroy(slot, pool.detach(slot));
    EXPECT_TRUE(pool.empty());
    EXPECT_TRUE(pool.release_all_chunks());
    const auto [first_slot, first] = pool.emplace(&owners[0]);
    EXPECT_EQ(first_slot, 0u);
    EXPECT_EQ(first->value, 0u);
}

#if defined(__cpp_exceptions)
TEST(LayoutDataSlabPool, FailedConstructionLeavesNoLiveSlotAndPreservesReuse) {
    int owner = 0;
    muse::SlabPool<ThrowingSlabValue, int, 16> pool;
    EXPECT_THROW(pool.emplace(&owner, true), std::runtime_error);
    EXPECT_TRUE(pool.empty());
    const auto [first_slot, first] = pool.emplace(&owner, false);
    EXPECT_EQ(first_slot, 0u);
    const auto [second_slot, second] = pool.emplace(&owner, false);
    EXPECT_EQ(second_slot, 1u);
    pool.finish_destroy(second_slot, pool.detach(second_slot));
    EXPECT_THROW(pool.emplace(&owner, true), std::runtime_error);
    EXPECT_EQ(pool.live_count(), 1u);
    const auto [reused_slot, reused] = pool.emplace(&owner, false);
    EXPECT_EQ(reused_slot, second_slot);
    EXPECT_EQ(reused, second);
    EXPECT_EQ(pool.detach(first_slot), first);
    pool.finish_destroy(first_slot, first);
}
#endif

TEST(LayoutDataSlabPool, FinishDestroyCanGrowPoolBeforePublishingDetachedSlot) {
    ReentrantSlabState state{};
    {
        ReentrantSlabPool pool;
        state.pool = &pool;
        const auto slot = pool.emplace(&state.owner, &state, true).first;
        pool.finish_destroy(slot, pool.detach(slot));
        EXPECT_EQ(state.destroyed, 1u);
        EXPECT_EQ(state.first_spawned_slot, 1u);
        EXPECT_EQ(pool.live_count(), 256u);
        EXPECT_EQ(pool.emplace(&state.owner, &state, false).first, slot);
    }
    EXPECT_EQ(state.destroyed, 258u);
}

TEST(LayoutDataSlabPool, DestructorDrainsSlotsEmplacedByPayloadDestructors) {
    ReentrantSlabState state{};
    {
        ReentrantSlabPool pool;
        state.pool = &pool;
        for (int i = 0; i < 64; ++i) pool.emplace(&state.owner, &state, i == 63);
    }
    EXPECT_EQ(state.first_spawned_slot, 62u);
    EXPECT_EQ(state.destroyed, 320u);
}

TEST(LayoutDataSlabPool, VisitsSkipEmptyLeadingChunkAndKeepTheHighBitLive) {
    std::array<std::uint32_t, 130> owners{};
    muse::SlabPool<SlabValue, std::uint32_t, 64> pool;
    for (std::uint32_t i = 0; i < owners.size(); ++i) {
        owners[i] = i;
        pool.emplace(&owners[i], i + 1000u);
    }
    for (std::uint32_t i = 0; i < 63; ++i) pool.finish_destroy(i, pool.detach(i));
    std::vector<std::uint32_t> chunk0_tail;
    pool.for_each_live([&](std::uint32_t &owner, SlabValue &) {
        if (owner < 64) chunk0_tail.push_back(owner);
    });
    EXPECT_EQ(chunk0_tail, (std::vector<std::uint32_t>{63}));
    pool.finish_destroy(63, pool.detach(63));
    for (std::uint32_t i = 65; i < 127; ++i) pool.finish_destroy(i, pool.detach(i));

    const std::vector<std::uint32_t> expected{64, 127, 128, 129};
    std::vector<std::uint32_t> visited;
    pool.for_each_live([&](std::uint32_t &owner, SlabValue &data) {
        EXPECT_EQ(data.value, owner + 1000u);
        visited.push_back(owner);
    });
    EXPECT_EQ(visited, expected);
    visited.clear();
    bool released_in_final_callback = false;
    pool.drain_owners([&](std::uint32_t &owner) {
        visited.push_back(owner);
        pool.finish_destroy(owner, pool.detach(owner));
        if (pool.empty()) released_in_final_callback = pool.release_all_chunks();
    });
    EXPECT_EQ(visited, expected);
    EXPECT_TRUE(released_in_final_callback);
    EXPECT_TRUE(pool.empty());
}

TEST(LayoutDataSlabPool, ReleaseAllChunksDuringConstructionIsRejected) {
    struct ReleasingSlabValue;
    using Pool = muse::SlabPool<ReleasingSlabValue, int, 16>;

    struct alignas(8) ReleasingSlabValue {
        std::size_t tag = 0;

        ReleasingSlabValue(Pool &pool, bool &released_during_ctor, bool fail, std::size_t t) : tag(t) {
            released_during_ctor = pool.release_all_chunks();
#if defined(__cpp_exceptions)
            if (fail) throw std::runtime_error("ctor failed after release attempt");
#else
            loia::ignore = fail;
#endif
        }
    };

    int owner = 0;
    Pool pool;
    bool released = true;
#if defined(__cpp_exceptions)
    EXPECT_THROW(pool.emplace(&owner, pool, released, true, 11u), std::runtime_error);
    EXPECT_FALSE(released);
    EXPECT_TRUE(pool.empty());
    EXPECT_TRUE(pool.release_all_chunks());
#endif

    released = true;
    const auto [slot, ptr] = pool.emplace(&owner, pool, released, false, 42u);
    EXPECT_FALSE(released);
    EXPECT_EQ(slot, 0u);
    EXPECT_EQ(ptr->tag, 42u);
    EXPECT_FALSE(pool.release_all_chunks());
    pool.finish_destroy(slot, pool.detach(slot));
    EXPECT_TRUE(pool.release_all_chunks());
}

TEST(LayoutDataStore, RepeatedDiscardRebuildPreservesMusicOverridesAndPublishedGeometry) {
    for (const char *fixture : {"tests/data/inputs/golden/chordline_path.mscx", "tests/data/inputs/golden/layout_elements.mscx",
                                "tests/data/inputs/golden/tab_grace_prebend.mscx",
                                "src/engraving/tests/playback/playbackeventsrenderer_data/trill_line_on_tied_notes.mscx",
                                "src/engraving/tests/playback/playbackmodel_data/spanners/spanners.mscx"}) {
        SCOPED_TRACE(fixture);
        auto opened = g_engine->open(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, fixture));
        ASSERT_TRUE(opened);
        expect_discard_rebuild_parity(**opened, master_of(**opened));
    }
}

TEST(LayoutDataStore, DiscardRebuildPreservesRichTextHarmonyAndExcerptOutput) {
    auto input = legacy_segment_fixture("");
    input.insert(input.find("<Chord>"), R"(<StaffText><text><b>Rich</b> <i>source</i><font size="14"/> text</text></StaffText>
<Harmony><harmonyInfo><root>14</root><name>7(b9)</name></harmonyInfo></Harmony>)");
    auto opened = g_engine->open(as_bytes(input));
    ASSERT_TRUE(opened);
    auto &document = **opened;
    using namespace mu::engraving;
    auto &master = master_of(document);
    auto *chord = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    ASSERT_TRUE(set_child_override(*chord, {AuthoredChildRole::STEM}, Pid::OFFSET, PropertyValue(muse::PointF(0.25, -0.5)),
                                   PropertyFlags::NOSTYLE));
    ASSERT_FALSE(chord->authored_overrides.entries.empty());
    ASSERT_TRUE(document.page_count());
    Harmony *harmony = nullptr;
    for (auto *object : engrave::document_objects(master)) {
        if (object->is_harmony()) harmony = to_harmony(object);
    }
    ASSERT_NE(harmony, nullptr);
    ASSERT_EQ(harmony->chords().size(), 1u);
    ASSERT_EQ(harmony->chords().front()->root_tpc(), 14);
    ASSERT_FALSE(harmony->ldata()->render_item_list().empty());
    EXPECT_TRUE(std::ranges::any_of(harmony->ldata()->render_item_list(),
                                    [](const HarmonyRenderItem &item) { return item.as_paren() != nullptr; }));
    expect_discard_rebuild_parity(document, master_of(document), {}, true);
    const auto outline = document.outline();
    ASSERT_TRUE(outline);
    ASSERT_TRUE(
        document.edit({loia::Vec<engrave::Op>::of(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(outline->parts.front().id)})}));
    const auto parts = document.outline();
    ASSERT_TRUE(parts);
    ASSERT_EQ(parts->excerpts.size(), 1u);
    const engrave::ScoreSel selection{parts->excerpts.front().id};
    auto selected = engrave::select_score(master_of(document), selection);
    ASSERT_TRUE(selected);
    expect_discard_rebuild_parity(document, **selected, selection);
}

TEST(LayoutDataStore, TeardownClearsBorrowersAndReusesRecursiveMeasureSlots) {
    using namespace mu::engraving;
    auto opened = g_engine->open(write470_fixture());
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);

    // Scratch store teardown detaches borrowers before item destruction.
    auto *chord = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    std::unique_ptr<Note> note(Factory::create_note(chord));
    {
        rendering::score::LayoutDataStore scratch(master);
        scratch.mut_data(*note);
        ASSERT_TRUE(note->has_layout_data());
        note->mutldata()->set_pos(3.25, 4.5);
    }
    EXPECT_FALSE(note->has_layout_data());
    EXPECT_EQ(note->ldata()->pos(LdAccess::MAYBE_NOTINITED), muse::PointF());
    note.reset();

    // Erasing a Measure with a layout-owned MMRest preserves live siblings and reuses both slab slots.
    rendering::score::LayoutDataStore scratch(master);
    std::unique_ptr<Measure> outer(Factory::create_measure(&master));
    std::unique_ptr<Measure> sibling(Factory::create_measure(&master));
    Measure *mm_rest = nullptr;
    {
        ScopedLayoutAllocation layout_alloc(master);
        mm_rest = Factory::create_measure(&master);
    }
    const auto *outer_data = scratch.mut_data(*outer);
    const auto *mm_rest_data = scratch.mut_data(*mm_rest);
    const auto *sibling_data = scratch.mut_data(*sibling);
    outer->set_mm_rest(mm_rest);
    sibling->mutldata()->set_pos(3.0, 4.0);
    ASSERT_EQ(scratch.size(), 3u);

    scratch.erase(*outer);
    EXPECT_FALSE(outer->has_layout_data());
    EXPECT_EQ(scratch.size(), 1u);
    EXPECT_EQ(scratch.find(*sibling), sibling_data);
    EXPECT_EQ(sibling->ldata()->pos(), muse::PointF(3.0, 4.0));

    std::unique_ptr<Measure> replacement(Factory::create_measure(&master));
    EXPECT_EQ(scratch.mut_data(*outer), outer_data);
    EXPECT_EQ(scratch.mut_data(*replacement), mm_rest_data);
    EXPECT_EQ(outer->mm_rest(), nullptr);
    scratch.clear();
    EXPECT_EQ(scratch.size(), 0u);
    EXPECT_FALSE(sibling->has_layout_data());
}

TEST(LayoutDataStore, SingleOwnerChildrenLayoutCopiesAndSpannerTeardownStaySound) {
    using namespace mu::engraving;
    auto opened = g_engine->open(engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "tests/data/inputs/golden/slurs.mscz"));
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));

    // No layout-owned child may appear in Score::owned_children_, DummyParent::owned_, or owned DOM children.
    const auto verify_item = [&](auto &&self, const EngravingItem &owner) -> void {
        for_each_owned_item_child(owner, [&](const EngravingItem *child) {
            if (!child) return;
            EXPECT_FALSE(child->is_layout_owned()) << owner.type_name() << " -> " << child->type_name();
            self(self, *child);
        });
    };
    for (const auto *child : master.owned_children()) {
        EXPECT_FALSE(child->is_layout_owned());
        if (child->is_engraving_item()) verify_item(verify_item, *to_engraving_item(child));
    }
    for (const auto *child : master.dummy()->owned()) {
        EXPECT_FALSE(child->is_layout_owned());
        if (child->is_engraving_item()) verify_item(verify_item, *to_engraving_item(child));
    }

    // Foreign shapes are cleared on item destruction; layout_copies_ remaps and retires cleanly.
    auto &store = *master.layout_data_store();
    std::unique_ptr<Articulation> borrowed(Factory::create_articulation(master.dummy()));
    borrowed->mutldata()->set_bbox(0.0, 0.0, 3.0, 3.0);
    std::unique_ptr<Articulation> holder(Factory::create_articulation(master.dummy()));
    Shape composite(Shape::Type::COMPOSITE);
    composite.add(RectF(0.0, 0.0, 3.0, 3.0), borrowed.get());
    holder->mutldata()->set_shape(composite);
    holder->mutldata()->set_mask(loia::Vec<RectF>::of(RectF(1.0, 1.0, 2.0, 2.0)));
    borrowed.reset();
    EXPECT_TRUE(holder->ldata()->shape().empty());
    EXPECT_EQ(holder->ldata()->mask().size(), 1u);

    std::unique_ptr<Articulation> src(Factory::create_articulation(master.dummy()));
    std::unique_ptr<Articulation> copy1;
    std::unique_ptr<Articulation> copy2;
    {
        ScopedLayoutAllocation layout_alloc(master);
        copy1.reset(Factory::create_articulation(master.dummy()));
        copy2.reset(Factory::create_articulation(master.dummy()));
    }
    store.register_layout_copy(*src, *copy1);
    store.register_layout_copy(*copy1, *copy2);
    EXPECT_EQ(store.layout_copy(*src), copy2.get());
    EXPECT_EQ(store.layout_copy(*copy1), copy2.get());
    store.retire_layout_copy(*copy2);
    EXPECT_EQ(store.layout_copy(*src), nullptr);
    EXPECT_EQ(store.layout_copy(*copy1), nullptr);

    // LayoutContext teardown clears grace-group pre-append links on layout-owned output segments.
    auto *measure = master.first_measure();
    auto *chord = to_chord(measure->first(SegmentType::CHORD_REST)->element(0));
    Segment *output_seg = nullptr;
    {
        ScopedLayoutAllocation layout_alloc(master);
        output_seg = Factory::create_segment(measure, SegmentType::END_BAR_LINE, measure->ticks());
    }
    measure->add_output_segment(output_seg);
    {
        rendering::score::LayoutContext ctx(&master);
        auto &group = ctx.update_grace_group(chord, true);
        output_seg->pre_append(&group, 0);
        ASSERT_EQ(output_seg->pre_appended_item(0), &group);
    }
    EXPECT_EQ(output_seg->pre_appended_item(0), nullptr);

    // Destroying a spanner after discard prunes chord spanner sets both cold and with live LayoutData.
    constexpr std::string_view four_chord_mscx = R"(<?xml version="1.0" encoding="UTF-8"?>
<museScore version="5.00"><Score><Division>480</Division>
<Part id="1"><Staff id="1"/><Instrument id="piano"><trackName>Piano</trackName></Instrument></Part>
<Staff id="1"><Measure><voice>
  <Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
  <Chord><durationType>quarter</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>
  <Chord><durationType>quarter</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>
  <Chord><durationType>quarter</durationType><Note><pitch>65</pitch><tpc>13</tpc></Note></Chord>
</voice></Measure></Staff></Score></museScore>)";
    auto spanner_doc = g_engine->open(as_bytes(four_chord_mscx));
    ASSERT_TRUE(spanner_doc);
    auto &spanner_master = master_of(**spanner_doc);
    std::vector<Chord *> chords;
    for (Segment *seg = spanner_master.first_measure()->first(SegmentType::CHORD_REST); seg; seg = seg->next(SegmentType::CHORD_REST)) {
        if (auto *el = seg->element(0); el && el->is_chord()) chords.push_back(to_chord(el));
    }
    ASSERT_EQ(chords.size(), 4u);
    const auto attach_slur = [&](Chord *start, Chord *end) -> Slur * {
        auto *slur = Factory::create_slur(spanner_master.dummy());
        slur->set_track(0);
        slur->set_track2(0);
        slur->set_tick(start->tick());
        slur->set_tick2(end->tick());
        slur->set_start_element(start);
        slur->set_end_element(end);
        spanner_master.add_spanner(slur);
        start->add_starting_spanner(slur);
        end->add_ending_spanner(slur);
        return slur;
    };
    auto *slur_warm = attach_slur(chords[0], chords[1]);
    auto *slur_cold = attach_slur(chords[2], chords[3]);
    spanner_master.ensure_layout();
    engrave::DocumentAccess::impl(**spanner_doc).discard_layout_output(spanner_master);
    ASSERT_EQ(spanner_master.layout_data_store()->size(), 0u);

    slur_cold->set_property(Pid::SPANNER_TICKS, Fraction(1, 8));
    spanner_master.remove_spanner(slur_cold);
    delete slur_cold;
    EXPECT_TRUE(chords[2]->starting_spanners().empty());
    EXPECT_TRUE(chords[3]->ending_spanners().empty());

    chords[0]->mutldata();
    chords[1]->mutldata();
    slur_warm->set_property(Pid::SPANNER_TICKS, Fraction(1, 8));
    spanner_master.remove_spanner(slur_warm);
    delete slur_warm;
    EXPECT_TRUE(chords[0]->starting_spanners().empty());
    EXPECT_TRUE(chords[1]->ending_spanners().empty());
    spanner_master.set_layout_all();
    spanner_master.ensure_layout();
}

TEST(LayoutBounds, SegmentRenderedTraversalMatchesOrderAndInvalidation) {
    using namespace mu::engraving;
    const auto input_path = engrave::fs::join(ENGRAVE_TEST_SOURCE_ROOT, "tests/data/inputs/golden/slurs.mscz");
    auto opened = g_engine->open(input_path);
    ASSERT_TRUE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));

    auto *measure = master.first_measure();
    ASSERT_NE(measure, nullptr);
    const auto &rendered = measure->ldata()->rendered;
    ASSERT_GE(rendered.size(), 2u);

    loia::Vec<Segment *> forward;
    for (auto *s = measure->rendered_first(); s; s = s->rendered_next()) forward.push_back(s);
    EXPECT_EQ(forward, rendered);

    loia::Vec<Segment *> reverse;
    for (auto *s = measure->rendered_last(); s; s = s->rendered_prev()) reverse.push_back(s);
    std::reverse(reverse.begin(), reverse.end());
    EXPECT_EQ(reverse, rendered);

    // An output segment inserted into the measure must update cached indices for all siblings.
    Segment *extra = nullptr;
    {
        ScopedLayoutAllocation layout_alloc(master);
        extra = Factory::create_segment(measure, SegmentType::TIME_TICK, Fraction(1, 8));
    }
    measure->add_output_segment(extra);
    const auto &after_insert = measure->ldata()->rendered;
    ASSERT_EQ(after_insert.size(), forward.size() + 1);
    loia::Vec<Segment *> rebuilt_forward;
    for (auto *s = measure->rendered_first(); s; s = s->rendered_next()) rebuilt_forward.push_back(s);
    EXPECT_EQ(rebuilt_forward, after_insert);
    loia::Vec<Segment *> rebuilt_reverse;
    for (auto *s = measure->rendered_last(); s; s = s->rendered_prev()) rebuilt_reverse.push_back(s);
    std::reverse(rebuilt_reverse.begin(), rebuilt_reverse.end());
    EXPECT_EQ(rebuilt_reverse, after_insert);

    // An orphan segment not present in rendered must return nullptr rather than mis-indexing.
    std::unique_ptr<Segment> orphan(Factory::create_segment(measure, SegmentType::TIME_TICK, Fraction(1, 16)));
    EXPECT_EQ(orphan->rendered_next(), nullptr);
    EXPECT_EQ(orphan->rendered_prev(), nullptr);

    // Clearing rendered falls back to the source linked list.
    measure->mutldata()->rendered.clear();
    std::vector<Segment *> source_forward;
    for (auto *s = measure->rendered_first(); s; s = s->rendered_next()) source_forward.push_back(s);
    std::vector<Segment *> expected_source;
    for (auto *s = measure->first(); s; s = s->next()) expected_source.push_back(s);
    EXPECT_EQ(source_forward, expected_source);
}

TEST(DestroyDispatch, NonPolymorphicDomAndDestroyingDelete) {
    using namespace mu::engraving;

    auto opened = g_engine->open(write470_fixture());
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);

    // Deleting a Chord via EngravingObject * must run ~Chord() (destroying its owned Note)
    // and deallocate with sizeof(Chord), with EngravingObject at offset 0.
    Chord *chord = Factory::create_chord(master.dummy());
    EXPECT_EQ(static_cast<const void *>(static_cast<const EngravingObject *>(chord)), static_cast<const void *>(chord));
    Note *note = Factory::create_note(chord);
    chord->add(note);
    const EID note_eid = note->assign_new_eid();
    ASSERT_EQ(master.eid_register()->item_from_eid(note_eid), note);
    EngravingObject *chord_obj = chord;
    delete chord_obj;
    EXPECT_EQ(master.eid_register()->item_from_eid(note_eid), nullptr);

    // Deleting a VBox via EngravingItem * must run ~VBox() and deallocate with sizeof(VBox).
    EngravingItem *vbox_item = Factory::create_v_box(&master);
    delete vbox_item;

    // Deleting a MasterScore via Score * must dispatch to ~MasterScore() (clearing
    // project->master_score()) and deallocate with sizeof(MasterScore).
    auto project = EngravingProject::create(master.services());
    Score *as_score = project->master_score();
    ASSERT_NE(as_score, nullptr);
    ASSERT_TRUE(as_score->is_master());
    ASSERT_TRUE(Score::is_alive(as_score));
    delete as_score;
    EXPECT_EQ(project->master_score(), nullptr);
    EXPECT_FALSE(Score::is_alive(as_score));

    // Deleting a non-master Score via EngravingObject * must dispatch to ~Score()
    // and deallocate with sizeof(Score).
    Score *excerpt = master.create_score();
    ASSERT_NE(excerpt, nullptr);
    ASSERT_FALSE(excerpt->is_master());
    ASSERT_TRUE(Score::is_alive(excerpt));
    EngravingObject *excerpt_obj = excerpt;
    delete excerpt_obj;
    EXPECT_FALSE(Score::is_alive(excerpt));

    // Null deletion through base pointer must be a no-op.
    EngravingObject *null_obj = nullptr;
    delete null_obj;
}

TEST(SegmentCompactElist, MultiWordBitmaskAndStaffShiftsAcross64TrackBoundary) {
    using namespace mu::engraving;
    constexpr staff_idx_t score_staves = 24;
    constexpr staff_idx_t initial_staves = 20;
    std::string mscx = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                       "<museScore version=\"5.00\"><Score><Division>480</Division>\n"
                       "<Part id=\"1\">";
    for (staff_idx_t s = 1; s <= score_staves; ++s) {
        mscx += "<Staff id=\"" + std::to_string(s) + "\"/>";
    }
    mscx += "<Instrument id=\"piano\"><trackName>Orchestra</trackName></Instrument></Part>\n";
    for (staff_idx_t s = 1; s <= score_staves; ++s) {
        mscx += "<Staff id=\"" + std::to_string(s) +
                "\"><Measure><voice><Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></Measure></Staff>\n";
    }
    mscx += "</Score></museScore>";

    auto opened = g_engine->open(as_bytes(mscx));
    ASSERT_TRUE(opened);
    auto &master = master_of(**opened);
    Measure *measure = master.first_measure();
    ASSERT_NE(measure, nullptr);
    ASSERT_EQ(master.nstaves(), score_staves);

    std::unique_ptr<Segment> seg(Factory::create_segment(measure, SegmentType::CHORD_REST, Fraction(0, 1)));
    ASSERT_EQ(seg->ntracks(), score_staves * voices);
    for (staff_idx_t s = score_staves; s > initial_staves; --s) {
        seg->remove_staff(s - 1);
    }
    ASSERT_EQ(seg->ntracks(), initial_staves * voices);
    EXPECT_FALSE(seg->has_elements());
    EXPECT_TRUE(seg->elist().empty());
    EXPECT_TRUE(seg->pre_appended_items().empty());
    EXPECT_EQ(seg->pre_appended_item(0), nullptr);
    EXPECT_EQ(seg->pre_appended_item(79), nullptr);

    // Independent dense model to cross-check every bitmask/rank operation across word boundaries.
    std::vector<EngravingItem *> expected(initial_staves * voices, nullptr);

    auto verify_against_model = [&]() {
        ASSERT_EQ(seg->ntracks(), expected.size());
        std::vector<EngravingItem *> expected_packed;
        for (track_idx_t t = 0; t < expected.size(); ++t) {
            EXPECT_EQ(seg->element(t), expected[t]) << "track=" << t;
            if (expected[t]) {
                EXPECT_EQ(expected[t]->track(), t) << "track=" << t;
                expected_packed.push_back(expected[t]);
            }
        }
        EXPECT_EQ(seg->element(expected.size()), nullptr);
        EXPECT_EQ(seg->element(expected.size() + 64), nullptr);
        EXPECT_EQ(seg->has_elements(), !expected_packed.empty());

        const auto actual = seg->elist();
        ASSERT_EQ(actual.size(), expected_packed.size());
        for (size_t i = 0; i < expected_packed.size(); ++i) {
            EXPECT_EQ(actual[i], expected_packed[i]) << "packed index=" << i;
        }

        const staff_idx_t nstaves = expected.size() / voices;
        for (staff_idx_t s = 0; s < nstaves; ++s) {
            EngravingItem *first_on_staff = nullptr;
            for (voice_idx_t v = 0; v < voices; ++v) {
                if (expected[s * voices + v]) {
                    first_on_staff = expected[s * voices + v];
                    break;
                }
            }
            EXPECT_EQ(seg->has_elements(s), first_on_staff != nullptr) << "staff=" << s;
            EXPECT_EQ(seg->first_element(s), first_on_staff) << "staff=" << s;
        }
        EXPECT_FALSE(seg->has_elements(nstaves));
        EXPECT_FALSE(seg->has_elements(muse::nidx));
        EXPECT_EQ(seg->first_element(nstaves), nullptr);
    };

    auto place_rest = [&](track_idx_t track) -> Rest * {
        if (EngravingItem *prev = seg->element(track)) {
            seg->set_element(track, nullptr);
            delete prev;
        }
        Rest *r = Factory::create_rest(seg.get());
        r->set_track(track);
        seg->set_element(track, r);
        expected[track] = r;
        return r;
    };

    // Populate tracks straddling both sides of the 64-track (16-staff) word boundary.
    const std::array<track_idx_t, 9> populated_tracks{0, 3, 59, 60, 63, 64, 67, 68, 79};
    for (track_idx_t t : populated_tracks) {
        place_rest(t);
    }
    verify_against_model();

    // Check has_elements(min_track, max_track) across word boundaries and edge ranges.
    EXPECT_TRUE(seg->has_elements(0, 0));
    EXPECT_FALSE(seg->has_elements(1, 2));
    EXPECT_TRUE(seg->has_elements(1, 3));
    EXPECT_FALSE(seg->has_elements(4, 58));
    EXPECT_TRUE(seg->has_elements(58, 59));
    EXPECT_FALSE(seg->has_elements(61, 62));
    EXPECT_TRUE(seg->has_elements(61, 63));
    EXPECT_TRUE(seg->has_elements(63, 64));
    EXPECT_TRUE(seg->has_elements(62, 65));
    EXPECT_FALSE(seg->has_elements(65, 66));
    EXPECT_FALSE(seg->has_elements(69, 78));
    EXPECT_TRUE(seg->has_elements(69, 79));
    EXPECT_TRUE(seg->has_elements(62, 100));
    EXPECT_FALSE(seg->has_elements(80, 120));
    EXPECT_FALSE(seg->has_elements(64, 63));

    // Overwrite and clear via set_element.
    {
        Rest *old_64 = to_rest(seg->element(64));
        Rest *replacement_64 = Factory::create_rest(seg.get());
        replacement_64->set_track(64);
        seg->set_element(64, replacement_64);
        expected[64] = replacement_64;
        delete old_64;
        verify_against_model();

        Rest *old_3 = to_rest(seg->element(3));
        seg->set_element(3, nullptr);
        expected[3] = nullptr;
        delete old_3;
        verify_against_model();
    }

    // Cross-word swap_elements: populated<->empty and populated<->populated.
    seg->swap_elements(60, 65);
    std::swap(expected[60], expected[65]);
    verify_against_model();

    seg->swap_elements(63, 64);
    std::swap(expected[63], expected[64]);
    verify_against_model();

    // Insert staves at 0, 15, 16, 17 (crossing the 64-track word boundary).
    for (staff_idx_t insert_at : {staff_idx_t{0}, staff_idx_t{15}, staff_idx_t{16}, staff_idx_t{17}}) {
        seg->insert_staff(insert_at);
        expected.insert(expected.begin() + insert_at * voices, voices, nullptr);
        verify_against_model();
    }

    // Also place elements on newly inserted boundary staves before removing staves across the boundary.
    place_rest(15 * voices + 2);
    place_rest(16 * voices + 1);
    place_rest(17 * voices + 3);
    verify_against_model();

    // Remove staves at 17, 16, 15, 0 (verifying word-boundary right-shift carry and element deletion).
    for (staff_idx_t remove_at : {staff_idx_t{17}, staff_idx_t{16}, staff_idx_t{15}, staff_idx_t{0}}) {
        seg->remove_staff(remove_at);
        expected.erase(expected.begin() + remove_at * voices, expected.begin() + (remove_at + 1) * voices);
        verify_against_model();
    }

    // Reorder staves across the 64-track word boundary via sort_staves (reverse order).
    {
        const staff_idx_t nstaves = expected.size() / voices;
        loia::Vec<staff_idx_t> dst;
        dst.reserve(nstaves);
        std::vector<EngravingItem *> reordered;
        reordered.reserve(expected.size());
        for (staff_idx_t i = 0; i < nstaves; ++i) {
            const staff_idx_t src = nstaves - 1 - i;
            dst.push_back(src);
            for (voice_idx_t v = 0; v < voices; ++v) {
                reordered.push_back(expected[src * voices + v]);
            }
        }
        seg->sort_staves(dst);
        expected = std::move(reordered);
        verify_against_model();
    }

    // Shrink from 20 staves down to 16 staves (2 mask words -> 1 inline mask word),
    // then grow 16 -> 17 (1 inline word -> 2 heap words carrying bits 60..63), then shrink back 17 -> 16.
    for (int i = 0; i < 4; ++i) {
        seg->remove_staff(15);
        expected.erase(expected.begin() + 15 * voices, expected.begin() + 16 * voices);
        verify_against_model();
    }
    EXPECT_EQ(seg->ntracks(), 64u);
    place_rest(60);
    place_rest(63);
    verify_against_model();

    seg->insert_staff(15);
    expected.insert(expected.begin() + 15 * voices, voices, nullptr);
    verify_against_model();
    EXPECT_EQ(seg->ntracks(), 68u);

    seg->remove_staff(15);
    expected.erase(expected.begin() + 15 * voices, expected.begin() + 16 * voices);
    verify_against_model();
    EXPECT_EQ(seg->ntracks(), 64u);
}

TEST(MeasureOps, RemoveMeasuresPreservesFirstKeySigAndRestoresFollowingTimeSig) {
    using namespace mu::engraving;
    constexpr std::string_view xml = R"(<?xml version="1.0" encoding="UTF-8"?>
<museScore version="5.00"><Score><Division>480</Division>
<Part id="1"><Staff id="1"/><Instrument id="piano"><trackName>Piano</trackName></Instrument></Part>
<Staff id="1">
  <Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig><Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></Measure>
  <Measure><voice><Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></Measure>
  <Measure><voice><KeySig><concertKey>1</concertKey></KeySig><Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></Measure>
  <Measure><voice><Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></Measure>
  <Measure len="3/4"><voice><TimeSig><sigN>3</sigN><sigD>4</sigD></TimeSig><Rest><durationType>measure</durationType><duration>3/4</duration></Rest></voice></Measure>
  <Measure len="3/4"><voice><Rest><durationType>measure</durationType><duration>3/4</duration></Rest></voice></Measure>
  <Measure len="3/4"><voice><Rest><durationType>measure</durationType><duration>3/4</duration></Rest></voice></Measure>
</Staff></Score></museScore>)";

    for (const loia::i32 last_index : {4, 5}) {
        SCOPED_TRACE(last_index);
        auto opened = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(opened) << opened.error().message.c_str();
        auto &document = **opened;
        auto &master = master_of(document);
        ASSERT_EQ(master.measures()->size(), 7u);

        const auto edited = document.edit(
            {loia::Vec<engrave::Op>::of(engrave::RemoveMeasures{engrave::MeasureIndex{4}, engrave::MeasureIndex{last_index}})});
        ASSERT_TRUE(edited) << edited.error().message.c_str();
        ASSERT_FALSE(edited->rejection) << edited->rejection->error.message.c_str();

        const size_t expected_measures = last_index == 4 ? 6u : 5u;
        ASSERT_EQ(master.measures()->size(), expected_measures);

        Staff *staff = master.staff(0);
        ASSERT_NE(staff, nullptr);

        // Bar 1 must remain in C major (no spurious G major key signature from the deleted range).
        Measure *bar1 = master.first_measure();
        ASSERT_NE(bar1, nullptr);
        EXPECT_EQ(staff->key(bar1->tick()), Key::C);
        if (Segment *ks_seg = bar1->find_segment(SegmentType::KEY_SIG, bar1->tick())) {
            if (EngravingItem *ks_item = ks_seg->element(0)) {
                EXPECT_EQ(to_key_sig(ks_item)->key(), Key::C);
            }
        }

        // Bar 3 must retain G major and bar 4 must retain 4/4.
        Measure *bar3 = bar1->next_measure()->next_measure();
        ASSERT_NE(bar3, nullptr);
        EXPECT_EQ(staff->key(bar3->tick()), Key::G);
        Measure *bar4 = bar3->next_measure();
        ASSERT_NE(bar4, nullptr);
        const TimeSig *bar4_ts = staff->time_sig(bar4->tick());
        ASSERT_NE(bar4_ts, nullptr);
        EXPECT_EQ(bar4_ts->sig(), Fraction(4, 4));

        // The measure immediately following the deleted range must inherit the explicit 3/4 TimeSig.
        Measure *after = bar4->next_measure();
        ASSERT_NE(after, nullptr);
        EXPECT_EQ(after->timesig(), Fraction(3, 4));
        Segment *after_ts_seg = after->find_segment(SegmentType::TIME_SIG, after->tick());
        ASSERT_NE(after_ts_seg, nullptr);
        TimeSig *after_ts = to_time_sig(after_ts_seg->element(0));
        ASSERT_NE(after_ts, nullptr);
        EXPECT_EQ(after_ts->sig(), Fraction(3, 4));
        ASSERT_NE(staff->time_sig(after->tick()), nullptr);
        EXPECT_EQ(staff->time_sig(after->tick())->sig(), Fraction(3, 4));
    }
}

TEST(MeasureOps, SetTimeSigOnMeasureWithSectionBreakPreservesBreakAndFollowingMeter) {
    using namespace mu::engraving;

    struct Case {
        const char *name;
        int total_bars;
        int break_bar;
        int target_bar;
    };

    const Case cases[] = {
        {"single_measure_with_section_break", 1, 0, 0},
        {"first_of_two_with_section_break", 2, 0, 0},
        {"middle_of_three_with_section_break", 3, 1, 1},
    };

    for (const Case &tc : cases) {
        SCOPED_TRACE(tc.name);
        std::string xml = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                          "<museScore version=\"5.00\"><Score><Division>480</Division>\n"
                          "<Part id=\"1\"><Staff id=\"1\"/><Instrument id=\"piano\"><trackName>Piano</trackName></Instrument></Part>\n"
                          "<Staff id=\"1\">\n";
        for (int b = 0; b < tc.total_bars; ++b) {
            xml += "<Measure>";
            if (b == tc.break_bar) {
                xml += "<LayoutBreak><subtype>section</subtype></LayoutBreak>";
            }
            xml += "<voice>";
            if (b == 0) {
                xml += "<TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>";
            }
            xml += "<Chord><durationType>whole</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>";
            xml += "</voice></Measure>\n";
        }
        xml += "</Staff></Score></museScore>";

        auto opened = g_engine->open(as_bytes(xml));
        ASSERT_TRUE(opened) << opened.error().message.c_str();
        auto &document = **opened;
        auto &master = master_of(document);
        ASSERT_EQ(master.measures()->size(), static_cast<size_t>(tc.total_bars));

        const auto edited = document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::MeasureIndex{tc.target_bar}, {3, 4}})});
        ASSERT_TRUE(edited) << edited.error().message.c_str();
        ASSERT_FALSE(edited->rejection) << edited->rejection->error.message.c_str();

        // Rewriting one 4/4 measure into 3/4 splits it into two 3/4 measures.
        const size_t expected_bars = static_cast<size_t>(tc.total_bars + 1);
        ASSERT_EQ(master.measures()->size(), expected_bars);

        loia::Vec<Measure *> bars;
        for (Measure *m = master.first_measure(); m; m = m->next_measure()) {
            bars.push_back(m);
        }
        ASSERT_EQ(bars.size(), expected_bars);

        const size_t rewritten_first = static_cast<size_t>(tc.target_bar);
        const size_t rewritten_last = rewritten_first + 1;
        EXPECT_EQ(bars[rewritten_first]->timesig(), Fraction(3, 4));
        EXPECT_EQ(bars[rewritten_last]->timesig(), Fraction(3, 4));

        for (size_t i = 0; i < bars.size(); ++i) {
            if (i == rewritten_last) {
                EXPECT_TRUE(bars[i]->section_break());
                EXPECT_NE(bars[i]->section_break_element(), nullptr);
            } else {
                EXPECT_FALSE(bars[i]->section_break());
            }
        }

        if (rewritten_last + 1 < bars.size()) {
            Measure *following = bars[rewritten_last + 1];
            EXPECT_EQ(following->timesig(), Fraction(4, 4));
            Segment *ts_seg = following->find_segment(SegmentType::TIME_SIG, following->tick());
            ASSERT_NE(ts_seg, nullptr);
            TimeSig *ts = to_time_sig(ts_seg->element(0));
            ASSERT_NE(ts, nullptr);
            EXPECT_EQ(ts->sig(), Fraction(4, 4));
            EXPECT_FALSE(ts->generated());
            EXPECT_FALSE(ts->show_courtesy_sig());
        }

        ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
    }
}

TEST(LayoutOwnership, BirthInvariantsAndLayoutDataOwnedTexts) {
    using namespace mu::engraving;
    constexpr std::string_view xml = R"(<?xml version="1.0" encoding="UTF-8"?>
<museScore version="5.00"><Score><Division>480</Division>
<Part id="1"><Staff id="1"/><Instrument id="piano"><trackName>Piano</trackName></Instrument></Part>
<Staff id="1">
  <Measure><voice>
    <TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
    <Chord>
      <durationType>quarter</durationType>
      <Articulation><subtype>Slap</subtype></Articulation>
      <Tapping><hand>right</hand></Tapping>
      <Note><Accidental><subtype>accidentalSharp</subtype></Accidental><pitch>61</pitch><tpc>21</tpc></Note>
    </Chord>
    <Rest><durationType>half</durationType></Rest>
    <Rest><durationType>quarter</durationType></Rest>
  </voice></Measure>
</Staff></Score></museScore>)";
    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &master = master_of(**opened);

    Segment *cr_seg = master.first_measure()->first(SegmentType::CHORD_REST);
    ASSERT_NE(cr_seg, nullptr);
    Chord *chord = to_chord(cr_seg->element(0));
    ASSERT_NE(chord, nullptr);
    ASSERT_FALSE(chord->is_layout_owned());

    Articulation *slap = nullptr;
    Tapping *tapping = nullptr;
    for (Articulation *art : chord->articulations()) {
        if (art->is_tapping()) {
            tapping = to_tapping(art);
        } else {
            slap = art;
        }
    }
    ASSERT_NE(slap, nullptr);
    ASSERT_NE(tapping, nullptr);
    EXPECT_EQ(slap->text(), nullptr);
    EXPECT_EQ(tapping->text(), nullptr);

    // clone_layout marks the entire cloned subtree layout-owned at birth without entering Score/Dummy ownership lists.
    const size_t owned_before = master.owned_children().size();
    const size_t dummy_before = master.dummy()->owned().size();
    {
        OwnedPtr<Chord> layout_clone(chord->clone_layout());
        ASSERT_NE(layout_clone.get(), nullptr);
        EXPECT_TRUE(layout_clone->is_layout_owned());
        ASSERT_EQ(layout_clone->notes().size(), 1u);
        EXPECT_TRUE(layout_clone->notes().front()->is_layout_owned());
        ASSERT_NE(layout_clone->notes().front()->accidental(), nullptr);
        EXPECT_TRUE(layout_clone->notes().front()->accidental()->is_layout_owned());
        for (Articulation *art : layout_clone->articulations()) {
            EXPECT_TRUE(art->is_layout_owned());
        }
        EXPECT_EQ(master.owned_children().size(), owned_before);
        EXPECT_EQ(master.dummy()->owned().size(), dummy_before);
    }

    // ScopedLayoutAllocation + Page/System inherent layout ownership at birth.
    {
        OwnedPtr<Page> page(Factory::create_page(&master));
        EXPECT_TRUE(page->is_layout_owned());
        OwnedPtr<Text> header(Factory::create_text(page.get(), TextStyleType::HEADER));
        EXPECT_TRUE(header->is_layout_owned());
        EXPECT_EQ(master.owned_children().size(), owned_before);
        EXPECT_EQ(master.dummy()->owned().size(), dummy_before);
    }

    // Layout creates Articulation::text and Tapping::text inside LayoutData as layout-owned children;
    // clearing LayoutDataStore tears them down cleanly.
    master.style().set(Sid::RH_TAPPING_SYMBOL_NORMAL_STAVE, RHTappingSymbol::T);
    ASSERT_TRUE((*opened)->render({.format = engrave::RenderFormat::SVG}));
    ASSERT_NE(slap->text(), nullptr);
    EXPECT_TRUE(slap->text()->is_layout_owned());
    ASSERT_NE(tapping->text(), nullptr);
    EXPECT_TRUE(tapping->text()->is_layout_owned());

    master.layout_data_store()->clear();
    EXPECT_EQ(slap->text(), nullptr);
    EXPECT_EQ(tapping->text(), nullptr);
}
