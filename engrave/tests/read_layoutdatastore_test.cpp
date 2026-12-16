#include <loia/macros/test.h>

import loia;
import loia.test;
import engrave.base;
import engrave.score.dom;
import engrave.score.editing;
import engrave.api.internal;
import engrave.test_core;

using namespace read_test;

namespace {
struct alignas(8) SlabValue {
    loia::usize value;
};

struct ReentrantSlabValue;
using ReentrantSlabPool = engrave::base::SlabPool<ReentrantSlabValue, int, 16>;

struct ReentrantSlabState {
    ReentrantSlabPool *pool;
    int owner = 0;
    unsigned destroyed = 0;
    loia::u32 first_spawned_slot = 0;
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

TEST("LayoutDataSlabPool/GrowthKeepsPayloadsStableAndVisitsOnlyLiveSlots") {
    loia::Array<loia::usize, 300> owners{};
    loia::Array<SlabValue *, owners.size()> payloads{};
    engrave::base::SlabPool<SlabValue, loia::usize, 64> pool;
    for (loia::usize i = 0; i < owners.size(); ++i) {
        owners[i] = i;
        const auto [slot, data] = pool.emplace(&owners[i]);
        REQUIRE(slot == i);
        CHECK(data->value == 0u);
        data->value = i + 1000;
        payloads[i] = data;
    }
    CHECK(pool.live_count() == owners.size());

    auto *dying = pool.detach(0);
    CHECK(dying == payloads[0]);
    CHECK(pool.live_count() == owners.size() - 1);
    CHECK(!pool.release_all_chunks());
    auto [fresh_slot, fresh] = pool.emplace(&owners[0], 1000u);
    CHECK(fresh_slot == owners.size());
    CHECK(fresh != dying);
    pool.finish_destroy(0, dying);
    auto [reused_slot, reused] = pool.emplace(&owners[0], 1000u);
    CHECK(reused_slot == 0u);
    CHECK(reused == payloads[0]);
    pool.finish_destroy(fresh_slot, pool.detach(fresh_slot));

    loia::usize visited = 0;
    pool.for_each_live([&](loia::usize &owner, SlabValue &data) {
        REQUIRE(owner < owners.size());
        CHECK((&owner) == (&owners[owner]));
        CHECK((&data) == payloads[owner]);
        CHECK(data.value == owner + 1000);
        ++visited;
    });
    CHECK(visited == owners.size());
    for (loia::u32 slot = 0; slot < owners.size(); ++slot) pool.finish_destroy(slot, pool.detach(slot));
    CHECK(pool.empty());
    CHECK(pool.release_all_chunks());
    const auto [first_slot, first] = pool.emplace(&owners[0]);
    CHECK(first_slot == 0u);
    CHECK(first->value == 0u);
}

TEST("LayoutDataSlabPool/FinishDestroyCanGrowPoolBeforePublishingDetachedSlot") {
    ReentrantSlabState state{};
    {
        ReentrantSlabPool pool;
        state.pool = &pool;
        const auto slot = pool.emplace(&state.owner, &state, true).first;
        pool.finish_destroy(slot, pool.detach(slot));
        CHECK(state.destroyed == 1u);
        CHECK(state.first_spawned_slot == 1u);
        CHECK(pool.live_count() == 256u);
        CHECK(pool.emplace(&state.owner, &state, false).first == slot);
    }
    CHECK(state.destroyed == 258u);
}

TEST("LayoutDataSlabPool/DestructorDrainsSlotsEmplacedByPayloadDestructors") {
    ReentrantSlabState state{};
    {
        ReentrantSlabPool pool;
        state.pool = &pool;
        for (int i = 0; i < 64; ++i) pool.emplace(&state.owner, &state, i == 63);
    }
    CHECK(state.first_spawned_slot == 62u);
    CHECK(state.destroyed == 320u);
}

TEST("LayoutDataSlabPool/VisitsSkipEmptyLeadingChunkAndKeepTheHighBitLive") {
    loia::Array<loia::u32, 130> owners{};
    engrave::base::SlabPool<SlabValue, loia::u32, 64> pool;
    for (loia::u32 i = 0; i < owners.size(); ++i) {
        owners[i] = i;
        pool.emplace(&owners[i], i + 1000u);
    }
    for (loia::u32 i = 0; i < 63; ++i) pool.finish_destroy(i, pool.detach(i));
    loia::Vec<loia::u32> chunk0_tail;
    pool.for_each_live([&](loia::u32 &owner, SlabValue &) {
        if (owner < 64) chunk0_tail.push_back(owner);
    });
    CHECK(chunk0_tail == loia::Vec<loia::u32>::of(63u));
    pool.finish_destroy(63, pool.detach(63));
    for (loia::u32 i = 65; i < 127; ++i) pool.finish_destroy(i, pool.detach(i));

    const auto expected = loia::Vec<loia::u32>::of(64u, 127u, 128u, 129u);
    loia::Vec<loia::u32> visited;
    pool.for_each_live([&](loia::u32 &owner, SlabValue &data) {
        CHECK(data.value == owner + 1000u);
        visited.push_back(owner);
    });
    CHECK(visited == expected);
    visited.clear();
    bool released_in_final_callback = false;
    pool.drain_owners([&](loia::u32 &owner) {
        visited.push_back(owner);
        pool.finish_destroy(owner, pool.detach(owner));
        if (pool.empty()) released_in_final_callback = pool.release_all_chunks();
    });
    CHECK(visited == expected);
    CHECK(released_in_final_callback);
    CHECK(pool.empty());
}

TEST("LayoutDataSlabPool/ReleaseAllChunksDuringConstructionIsRejected") {
    struct ReleasingSlabValue;
    using Pool = engrave::base::SlabPool<ReleasingSlabValue, int, 16>;

    struct alignas(8) ReleasingSlabValue {
        loia::usize tag = 0;

        ReleasingSlabValue(Pool &pool, bool &released_during_ctor, loia::usize t) : tag(t) {
            released_during_ctor = pool.release_all_chunks();
        }
    };

    int owner = 0;
    Pool pool;
    bool released = true;
    const auto [slot, ptr] = pool.emplace(&owner, pool, released, 42u);
    CHECK(!released);
    CHECK(slot == 0u);
    CHECK(ptr->tag == 42u);
    CHECK(!pool.release_all_chunks());
    pool.finish_destroy(slot, pool.detach(slot));
    CHECK(pool.release_all_chunks());
}

TEST("LayoutDataStore/RepeatedDiscardRebuildPreservesMusicOverridesAndPublishedGeometry") {
    for (const char *fixture : {"tests/data/inputs/golden/chordline_path.mscx", "tests/data/inputs/golden/layout_elements.mscx",
                                "tests/data/inputs/golden/tab_grace_prebend.mscx",
                                "engrave/tests/score/playback/playbackeventsrenderer_data/trill_line_on_tied_notes.mscx",
                                "engrave/tests/score/playback/playbackmodel_data/spanners/spanners.mscx"}) {
        INFO("{}", fixture);
        auto opened = g_engine->open(engrave::fs::join(engrave::test::source_root(), fixture));
        REQUIRE(opened);
        expect_discard_rebuild_parity(**opened, master_of(**opened));
    }
}

TEST("LayoutDataStore/DiscardRebuildPreservesRichTextHarmonyAndExcerptOutput") {
    auto input = legacy_segment_fixture("");
    insert_before(input, "<Chord>", R"(<StaffText><text><b>Rich</b> <i>source</i><font size="14"/> text</text></StaffText>
<Harmony><harmonyInfo><root>14</root><name>7(b9)</name></harmonyInfo></Harmony>)");
    auto opened = g_engine->open(as_bytes(input));
    REQUIRE(opened);
    auto &document = **opened;
    using namespace engrave::score;
    auto &master = master_of(document);
    auto *chord = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    REQUIRE(set_child_override(*chord, {AuthoredChildRole::STEM}, Pid::OFFSET, PropertyValue(engrave::base::PointF(0.25, -0.5)),
                               PropertyFlags::NOSTYLE));
    REQUIRE(!chord->authored_overrides.entries().empty());
    REQUIRE(document.page_count());
    Harmony *harmony = nullptr;
    for (auto *object : engrave::document_objects(master)) {
        if (object->is_harmony()) harmony = to_harmony(object);
    }
    REQUIRE(harmony != nullptr);
    REQUIRE(harmony->chords().size() == 1u);
    REQUIRE(harmony->chords().front()->root_tpc() == 14);
    const auto &render_items = harmony->ldata()->render_item_list();
    REQUIRE(!render_items.empty());
    CHECK(loia::any_of(render_items.begin(), render_items.end(), [](const HarmonyRenderItem &item) { return item.as_paren() != nullptr; }));
    expect_discard_rebuild_parity(document, master_of(document), {}, true);
    const auto outline = document.outline();
    REQUIRE(outline);
    REQUIRE(document.edit({loia::Vec<engrave::Op>::of(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(outline->parts.front().id)})}));
    const auto parts = document.outline();
    REQUIRE(parts);
    REQUIRE(parts->excerpts.size() == 1u);
    const engrave::ScoreSel selection{parts->excerpts.front().id};
    auto selected = engrave::select_score(master_of(document), selection);
    REQUIRE(selected);
    expect_discard_rebuild_parity(document, **selected, selection);
}

TEST("LayoutDataStore/RangePassCompletesOnlyDirtyCompositeShapesWithFullLayoutParity") {
    using namespace engrave::score;
    auto opened = g_engine->open(engrave::fs::join(engrave::test::source_root(), "tests/data/inputs/evening.musicxml"));
    REQUIRE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    // Range passes stop at the first page that lays out as before, so spread
    // the score over several pages.
    {
        Command cmd(master);
        master.append_measures(120);
        cmd.commit();
    }
    master.ensure_layout();
    REQUIRE(master.pages().size() >= 4u);
    auto *store = master.layout_data_store();
    REQUIRE(store != nullptr);
    const auto &output = store->score_output();
    CHECK(output.published_composites > 0u);
    CHECK(output.completed_composites == output.published_composites);

    const auto composite_shapes = [&] {
        loia::Vec<loia::Pair<const EngravingItem *, Shape>> shapes;
        for (Measure *m = master.first_measure(); m; m = m->next_measure()) {
            for (Segment *s = m->first(SegmentType::CHORD_REST); s; s = s->next(SegmentType::CHORD_REST)) {
                for (EngravingItem *el : s->elist()) {
                    if (!el || !el->has_layout_data()) continue;
                    shapes.emplace_back(el, el->ldata()->shape(LdAccess::MAYBE_NOTINITED));
                    if (!el->is_chord()) continue;
                    for (Chord *grace : to_chord(el)->grace_notes()) {
                        if (grace->has_layout_data()) shapes.emplace_back(grace, grace->ldata()->shape(LdAccess::MAYBE_NOTINITED));
                    }
                }
            }
        }
        return shapes;
    };

    // A pitch edit on the first page invalidates one measure.
    Note *note = nullptr;
    for (Measure *m = master.first_measure(); m && !note; m = m->next_measure()) {
        for (Segment *s = m->first(SegmentType::CHORD_REST); s && !note; s = s->next(SegmentType::CHORD_REST)) {
            if (EngravingItem *el = s->element(0); el && el->is_chord()) note = to_chord(el)->notes().front();
        }
    }
    REQUIRE(note != nullptr);
    {
        Command cmd(master);
        note->change_property(Pid::PITCH, note->pitch() + 2);
        cmd.commit();
    }
    const auto range_layouts = master.layout_data_store()->layout_state.range_count;
    master.ensure_layout();
    REQUIRE(master.layout_data_store()->layout_state.range_count == range_layouts + 1);
    CHECK(output.completed_composites > 0u);
    CHECK(output.completed_composites * 2u < output.published_composites, "{} of {}", output.completed_composites,
          output.published_composites);
    const auto range_shapes = composite_shapes();
    const engrave::RenderOptions render{.format = engrave::RenderFormat::SVG};
    const auto range_render = document.render(render);
    REQUIRE(range_render);

    // A full pass from scratch must publish exactly the same shapes and pages.
    engrave::DocAccess::impl(document).discard_layout_output(master);
    master.ensure_layout();
    CHECK(output.completed_composites == output.published_composites);
    const auto full_shapes = composite_shapes();
    REQUIRE(full_shapes.size() == range_shapes.size());
    for (loia::usize i = 0; i < full_shapes.size(); ++i) {
        INFO("{} {}", i, full_shapes[i].first->type_name());
        CHECK(full_shapes[i].first == range_shapes[i].first);
        CHECK(full_shapes[i].second.equal(range_shapes[i].second));
    }
    const auto full_render = document.render(render);
    REQUIRE(full_render);
    CHECK(full_render->pages == range_render->pages);
}

TEST("LayoutDataStore/SparseRanksRejectStaleIdentityAndReclaimAcrossBothPools") {
    using namespace engrave::score;
    auto opened = g_engine->open(write470_fixture());
    REQUIRE(opened);
    auto &master = master_of(**opened);
    DeletePtr<Articulation> owner(Factory::create_articulation(master.dummy()));
    DeletePtr<Articulation> other(Factory::create_articulation(master.dummy()));
    auto *data = master.layout_data_store()->mut_data(*owner);
    rendering::score::LayoutDirectory dir;
    CHECK(!dir.find({}, *owner));
    CHECK(!dir.publish(DomId::make(1, 1, ElementType::MAXTYPE), *owner, *data, 0));
    CHECK(!dir.publish(DomId::make(1, 1, ElementType::INVALID), *owner, *data, 0));
    CHECK(!dir.page_count());
    loia::Vec<DomId> ids;
    // Unsorted keys on both sides of each rank boundary and the last legal slot.
    for (bool layout : {false, true}) {
        for (loia::u32 index : {DomId::slot_mask - 1u, 4095u * 64u, 64u * 64u, 0u, 64u, 63u * 64u, 64u << 18, 63u << 18, 1u << 18}) {
            const auto id = DomId::make(index + 1, 17, owner->type(), layout);
            const auto stale = DomId::make(index + 1, 16, owner->type(), layout);
            REQUIRE(dir.publish(id, *owner, *data, index));
            ids.push_back(id);
            CHECK(!dir.publish(stale, *owner, *data, 0));
            CHECK(!dir.find(id, *other));
            CHECK(!dir.find(stale, *owner));
            CHECK(!dir.retire(id, *other));
            CHECK(!dir.retire(stale, *owner));
            REQUIRE(dir.find(id, *owner));
            CHECK(dir.find(id, *owner)->slot == index);
        }
    }
    CHECK(dir.page_count() == ids.size());
    while (!ids.empty()) {
        auto it = ids.begin() + ids.size() / 3;
        REQUIRE(dir.retire(*it, *owner));
        CHECK(!dir.retire(*it, *owner));
        ids.erase(it);
        CHECK(dir.page_count() == ids.size());
        for (const auto id : ids) {
            REQUIRE(dir.find(id, *owner));
            CHECK(dir.find(id, *owner)->slot == id.index());
        }
    }
}

TEST("LayoutDataStore/ThirtyTwoResidentExcerptRangesChargeOnlyOccupiedChunks") {
    using namespace engrave::score;
    auto opened = g_engine->open(write470_fixture());
    REQUIRE(opened);
    auto &master = master_of(**opened);
    DeletePtr<Articulation> owner(Factory::create_articulation(master.dummy()));
    auto *data = master.layout_data_store()->mut_data(*owner);
    // Model disjoint allocations in the shared authored pool without requiring
    // 320,000 heavyweight payloads. Each directory remains resident throughout.
    loia::Array<rendering::score::LayoutDirectory, 32> stores;
    constexpr loia::u32 count = 10000;
    loia::usize pages = 0;
    for (loia::u32 e = 0; e < stores.size(); ++e) {
        auto &dir = stores[e];
        const auto start = 500000003u + e * count;
        for (loia::u32 i = 0; i < count; ++i) {
            REQUIRE(dir.publish(DomId::make(start + i + 1, 1, owner->type()), *owner, *data, i));
        }
        CHECK(dir.page_count() == (start + count - 1) / 64 - start / 64 + 1);
        pages += dir.page_count();
    }
    CHECK(pages <= stores.size() * ((count + 63) / 64 + 1));
    for (loia::u32 e = 0; e < stores.size(); ++e) {
        const auto start = 500000003u + e * count;
        for (loia::u32 i = 0; i < count; ++i) {
            REQUIRE(stores[e].retire(DomId::make(start + i + 1, 1, owner->type()), *owner));
        }
        CHECK(stores[e].page_count() == 0u);
    }
}

TEST("LayoutDataStore/SharedStylesDetachValuesAndPrecomputedDistances") {
    using namespace engrave::score;
    MStyle source;
    source.set_spatium(2.0);
    source.set(Sid::STAFF_DISTANCE, Spatium(4.0));
    MStyle copy = source;
    CHECK(&copy.value(Sid::STAFF_DISTANCE) == &source.value(Sid::STAFF_DISTANCE));
    CHECK(copy.revision() == source.revision());
    copy.set_spatium(3.0);
    CHECK(&copy.value(Sid::STAFF_DISTANCE) != &source.value(Sid::STAFF_DISTANCE));
    CHECK(copy.revision() != source.revision());
    CHECK(copy.value_absolute(Sid::STAFF_DISTANCE) == 12.0);
    CHECK(source.value_absolute(Sid::STAFF_DISTANCE) == 8.0);
    copy.clear(Sid::STAFF_DISTANCE);
    CHECK(!copy.has_explicit_value(Sid::STAFF_DISTANCE));
    CHECK(source.has_explicit_value(Sid::STAFF_DISTANCE));
    AuthoredOverrideTable table;
    table.set({{}, Pid::VISIBLE, false});
    AuthoredOverrideTable clone = table;
    clone.erase({}, Pid::VISIBLE);
    CHECK(table.find({}, Pid::VISIBLE));
    CHECK(!clone.find({}, Pid::VISIBLE));
}

TEST("LayoutDataStore/ConstLookupRetiresReusedDomSlotsAndRestoresNestedScopes") {
    using namespace engrave::score;
    auto first = g_engine->open(write470_fixture());
    auto second = g_engine->open(write470_fixture());
    REQUIRE(first);
    REQUIRE(second);
    auto &master = master_of(**first);
    auto &other = master_of(**second);
    auto &store = *master.layout_data_store();
    const auto &view = store;
    const auto initial_size = store.size();
    DomId previous;
    {
        DeletePtr<Articulation> source(Factory::create_articulation(master.dummy()));
        const Articulation &item = *source;
        previous = item.dom_id();
        REQUIRE(previous);
        CHECK(!previous.is_layout_pool());
        Articulation::LayoutData *payload = store.mut_data(item);
        CHECK(view.find(item) == payload);
        CHECK(item.ldata() == payload);
        CHECK(other.layout_data_store()->find(item) == nullptr);
        ScopedLayoutAllocation allocation(store);
        CHECK(master.is_layout_allocation_active());
        {
            ScopedLayoutAllocation nested(*other.layout_data_store());
            CHECK(!master.is_layout_allocation_active());
            CHECK(other.is_layout_allocation_active());
        }
        CHECK(master.is_layout_allocation_active());
        CHECK(!other.is_layout_allocation_active());
        DeletePtr<Articulation> display(Factory::create_articulation(master.dummy()));
        REQUIRE(display->dom_id().is_layout_pool());
        CHECK(store.mut_data(*display) != payload);
        CHECK(view.find(item) == payload);
    }
    CHECK(!master.is_layout_allocation_active());
    CHECK(store.size() == initial_size);
    DeletePtr<Articulation> replacement(Factory::create_articulation(master.dummy()));
    REQUIRE(replacement->dom_id().index() == previous.index());
    CHECK(replacement->dom_id().generation() != previous.generation());
    CHECK(view.find(*replacement) == nullptr);
    CHECK(store.mut_data(*replacement) != nullptr);
    store.erase(*replacement);
    CHECK(view.find(*replacement) == nullptr);
    CHECK(store.size() == initial_size);
}

TEST("LayoutDataStore/TeardownClearsBorrowersAndReusesRecursiveMeasureSlots") {
    using namespace engrave::score;
    auto opened = g_engine->open(write470_fixture());
    REQUIRE(opened);
    auto &master = master_of(**opened);

    // A scratch store owns its own layout pool. Bind it for the duration of the test.
    struct Scratch {
        Score &score;
        rendering::score::LayoutDataStore *previous;
        rendering::score::LayoutDataStore store;

        explicit Scratch(Score &s) : score(s), previous(s.layout_data_store()), store(s) { score.bind_layout_data_store(&store); }

        ~Scratch() {
            store.detach_score();
            score.bind_layout_data_store(previous);
        }
    };

    auto *persistent = master.layout_data_store();
    auto *resident = master.first_measure();
    auto *saved = persistent->mut_data(*resident);
    const auto pages = persistent->page_count();
    {
        Scratch binding(master);
        CHECK(binding.store.page_count() == 0u);
        CHECK(binding.store.mut_data(*resident) != saved);
        CHECK(persistent->find(*resident) == saved);
        CHECK(binding.store.page_count() == 1u);
    }
    CHECK(persistent->find(*resident) == saved);
    CHECK(persistent->page_count() == pages);
    // Scratch store teardown detaches borrowers before item destruction.
    auto *chord = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    DeletePtr<Note> note(Factory::create_note(chord));
    {
        Scratch binding(master);
        auto &scratch = binding.store;
        scratch.mut_data(*note);
        REQUIRE(note->has_layout_data());
        note->mutldata()->set_pos(3.25, 4.5);
    }
    CHECK(!note->has_layout_data());
    CHECK(note->ldata()->pos(LdAccess::MAYBE_NOTINITED) == engrave::base::PointF());
    note.reset();

    // Erasing a Measure with a layout-owned MMRest preserves live siblings and reuses both slab slots.
    Scratch binding(master);
    auto &scratch = binding.store;
    DeletePtr<Measure> outer(Factory::create_measure(&master));
    DeletePtr<Measure> sibling(Factory::create_measure(&master));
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
    REQUIRE(scratch.size() == 3u);

    scratch.erase(*outer);
    CHECK(!outer->has_layout_data());
    CHECK(scratch.size() == 1u);
    CHECK(scratch.page_count() == 1u);
    CHECK(scratch.find(*sibling) == sibling_data);
    CHECK(sibling->ldata()->pos() == engrave::base::PointF(3.0, 4.0));

    DeletePtr<Measure> replacement(Factory::create_measure(&master));
    CHECK(scratch.mut_data(*outer) == outer_data);
    CHECK(scratch.mut_data(*replacement) == mm_rest_data);
    CHECK(outer->mm_rest() == nullptr);
    scratch.clear();
    CHECK(scratch.size() == 0u);
    CHECK(scratch.page_count() == 0u);
    CHECK(!sibling->has_layout_data());
}

TEST("LayoutDataStore/SingleOwnerChildrenLayoutCopiesAndSpannerTeardownStaySound") {
    using namespace engrave::score;
    auto opened = g_engine->open(engrave::fs::join(engrave::test::source_root(), "tests/data/inputs/golden/slurs.mscz"));
    REQUIRE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    REQUIRE(document.render({.format = engrave::RenderFormat::SVG}));

    // No layout-owned child may appear in Score::owned_children_, DummyParent::owned_, or owned DOM children.
    const auto verify_item = [&](auto &&self, const EngravingItem &owner) -> void {
        for_each_owned_item_child(owner, [&](const EngravingItem *child) {
            if (!child) return;
            CHECK(!child->is_layout_owned(), "{} -> {}", owner.type_name(), child->type_name());
            self(self, *child);
        });
    };
    for (const auto *child : master.owned_children()) {
        CHECK(!child->is_layout_owned());
        if (child->is_engraving_item()) verify_item(verify_item, *to_engraving_item(child));
    }
    for (const auto *child : master.dummy()->owned()) {
        CHECK(!child->is_layout_owned());
        if (child->is_engraving_item()) verify_item(verify_item, *to_engraving_item(child));
    }

    // Foreign shapes are cleared on item destruction; layout_copies_ remaps and retires cleanly.
    auto &store = *master.layout_data_store();
    DeletePtr<Articulation> borrowed(Factory::create_articulation(master.dummy()));
    borrowed->mutldata()->set_bbox(0.0, 0.0, 3.0, 3.0);
    DeletePtr<Articulation> holder(Factory::create_articulation(master.dummy()));
    Shape composite(Shape::Type::COMPOSITE);
    composite.add(RectF(0.0, 0.0, 3.0, 3.0), borrowed.get());
    holder->mutldata()->set_shape(composite);
    holder->mutldata()->set_mask(loia::Vec<RectF>::of(RectF(1.0, 1.0, 2.0, 2.0)));
    borrowed.reset();
    CHECK(holder->ldata()->shape().empty());
    CHECK(holder->ldata()->mask().size() == 1u);

    DeletePtr<Articulation> src(Factory::create_articulation(master.dummy()));
    DeletePtr<Articulation> copy1;
    DeletePtr<Articulation> copy2;
    {
        ScopedLayoutAllocation layout_alloc(master);
        copy1.reset(Factory::create_articulation(master.dummy()));
        copy2.reset(Factory::create_articulation(master.dummy()));
    }
    store.register_layout_copy(*src, *copy1);
    store.register_layout_copy(*copy1, *copy2);
    CHECK(store.layout_copy(*src) == copy2.get());
    CHECK(store.layout_copy(*copy1) == copy2.get());
    store.retire_layout_copy(*copy2);
    CHECK(store.layout_copy(*src) == nullptr);
    CHECK(store.layout_copy(*copy1) == nullptr);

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
        rendering::score::LayoutContext ctx(master, *master.layout_data_store());
        auto &group = ctx.update_grace_group(chord, true);
        output_seg->pre_append(&group, 0);
        REQUIRE(output_seg->pre_appended_item(0) == (&group));
    }
    CHECK(output_seg->pre_appended_item(0) == nullptr);

    // Destroying a spanner after discard prunes chord spanner sets both cold and with live LayoutData.
    constexpr loia::StrView four_chord_mscx = R"(<?xml version="1.0" encoding="UTF-8"?>
<museScore version="5.00"><Score><Division>480</Division>
<Part id="1"><Staff id="1"/><Instrument id="piano"><trackName>Piano</trackName></Instrument></Part>
<Staff id="1"><Measure><voice>
  <Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
  <Chord><durationType>quarter</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>
  <Chord><durationType>quarter</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>
  <Chord><durationType>quarter</durationType><Note><pitch>65</pitch><tpc>13</tpc></Note></Chord>
</voice></Measure></Staff></Score></museScore>)";
    auto spanner_doc = g_engine->open(as_bytes(four_chord_mscx));
    REQUIRE(spanner_doc);
    auto &spanner_master = master_of(**spanner_doc);
    loia::Vec<Chord *> chords;
    for (Segment *seg = spanner_master.first_measure()->first(SegmentType::CHORD_REST); seg; seg = seg->next(SegmentType::CHORD_REST)) {
        if (auto *el = seg->element(0); el && el->is_chord()) chords.push_back(to_chord(el));
    }
    REQUIRE(chords.size() == 4u);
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
    engrave::DocAccess::impl(**spanner_doc).discard_layout_output(spanner_master);
    REQUIRE(spanner_master.layout_data_store()->size() == 0u);

    // One closed wave must prune both warm and cold chords and clear fallback
    // skyline references even on a system with no layout payload.
    auto &sp_store = *spanner_master.layout_data_store();
    chords[0]->mutldata();
    chords[1]->mutldata();
    auto *system = sp_store.create_system();
    sp_store.score_output().systems.push_back(system);
    auto *staff = system->insert_staff(0);
    staff->skyline().north().elements().push_back(ShapeElement(RectF(0, 0, 1, 1), slur_cold));
    sp_store.note_shape_written();
    {
        rendering::score::LayoutDataStore::RetirementBatch batch(sp_store);
        batch.add_live(*slur_warm);
        batch.add_live(*slur_cold);
        batch.add_live(*slur_cold);
        batch.add_live(*spanner_master.first_measure());
        batch.add_live(*spanner_master.first_measure());
        REQUIRE(!chords[0]->starting_spanners().empty());
        REQUIRE(!chords[2]->starting_spanners().empty());
        batch.flush_before_destroy();
        CHECK(staff->skyline().north().elements().empty());
        CHECK(chords[0]->starting_spanners().empty());
        CHECK(chords[1]->ending_spanners().empty());
        CHECK(chords[2]->starting_spanners().empty());
        CHECK(chords[3]->ending_spanners().empty());
        batch.flush_before_destroy();
    }
    sp_store.score_output().systems.pop_back();
    delete system;
    // Repeat with the eager destructor paths as a parity check.
    chords[0]->add_starting_spanner(slur_warm);
    chords[1]->add_ending_spanner(slur_warm);
    chords[2]->add_starting_spanner(slur_cold);
    chords[3]->add_ending_spanner(slur_cold);
    slur_cold->set_property(Pid::SPANNER_TICKS, Fraction(1, 8));
    spanner_master.remove_spanner(slur_cold);
    delete slur_cold;
    CHECK(chords[2]->starting_spanners().empty());
    CHECK(chords[3]->ending_spanners().empty());

    chords[0]->mutldata();
    chords[1]->mutldata();
    slur_warm->set_property(Pid::SPANNER_TICKS, Fraction(1, 8));
    spanner_master.remove_spanner(slur_warm);
    delete slur_warm;
    CHECK(chords[0]->starting_spanners().empty());
    CHECK(chords[1]->ending_spanners().empty());
    spanner_master.set_layout_all();
    spanner_master.ensure_layout();
}

TEST("LayoutBounds/SegmentRenderedTraversalMatchesOrderAndInvalidation") {
    using namespace engrave::score;
    const auto input_path = engrave::fs::join(engrave::test::source_root(), "tests/data/inputs/golden/slurs.mscz");
    auto opened = g_engine->open(input_path);
    REQUIRE(opened);
    auto &document = **opened;
    auto &master = master_of(document);
    REQUIRE(document.render({.format = engrave::RenderFormat::SVG}));

    auto *measure = master.first_measure();
    REQUIRE(measure != nullptr);
    const auto &rendered = measure->ldata()->rendered;
    const loia::Vec<const Segment *> expected_rendered(rendered.begin(), rendered.end());
    REQUIRE(rendered.size() >= 2u);

    loia::Vec<const Segment *> forward;
    for (const auto *s : measure->rendered()) forward.push_back(s);
    CHECK(forward == expected_rendered);

    loia::Vec<const Segment *> reverse;
    for (const auto *s : measure->rendered().reversed()) reverse.push_back(s);
    loia::reverse(reverse.begin(), reverse.end());
    CHECK(reverse == expected_rendered);

    // An output segment inserted into the measure must update cached indices for all siblings.
    Segment *extra = nullptr;
    {
        ScopedLayoutAllocation layout_alloc(master);
        extra = Factory::create_segment(measure, SegmentType::TIME_TICK, Fraction(1, 8));
    }
    measure->add_output_segment(extra);
    const auto &after_insert = measure->ldata()->rendered;
    const loia::Vec<const Segment *> expected_after_insert(after_insert.begin(), after_insert.end());
    REQUIRE(after_insert.size() == forward.size() + 1);
    loia::Vec<const Segment *> rebuilt_forward;
    for (const auto *s : measure->rendered()) rebuilt_forward.push_back(s);
    CHECK(rebuilt_forward == expected_after_insert);
    loia::Vec<const Segment *> rebuilt_reverse;
    for (const auto *s : measure->rendered().reversed()) rebuilt_reverse.push_back(s);
    loia::reverse(rebuilt_reverse.begin(), rebuilt_reverse.end());
    CHECK(rebuilt_reverse == expected_after_insert);

    const auto view = measure->rendered();
    CHECK(view.find_segment_r(SegmentType::TIME_TICK, Fraction(1, 8)) == extra);
    CHECK(view.segments(SegmentType::TIME_TICK).first() == extra);
    REQUIRE(extra->ldata()->rendered_index > 0u);
    REQUIRE(extra->ldata()->rendered_index + 1 < after_insert.size());
    CHECK(view.after(*extra).first() == after_insert[extra->ldata()->rendered_index + 1]);
    CHECK(view.before(*extra).first() == after_insert[extra->ldata()->rendered_index - 1]);
    CHECK(view.before(*view.first()).empty());
    CHECK(view.after(*view.last()).empty());
    {
        LayoutReadBarrier barrier;
        CHECK(measure->segments_view(SegmentType::TIME_TICK).empty());
    }

    // An orphan segment not present in rendered must return nullptr rather than mis-indexing.
    DeletePtr<Segment> orphan(Factory::create_segment(measure, SegmentType::TIME_TICK, Fraction(1, 16)));
    CHECK(rendered_after(*orphan).first() == nullptr);
    CHECK(rendered_before(*orphan).first() == nullptr);

    // Clearing rendered falls back to the source handle list.
    measure->mutldata()->rendered.clear();
    loia::Vec<const Segment *> source_forward;
    for (const auto *s : measure->rendered()) source_forward.push_back(s);
    loia::Vec<const Segment *> expected_source;
    for (const auto *s = measure->first(); s; s = s->next()) expected_source.push_back(s);
    CHECK(source_forward == expected_source);
}

TEST("DestroyDispatch/NonPolymorphicDomAndDestroyingDelete") {
    using namespace engrave::score;

    auto opened = g_engine->open(write470_fixture());
    REQUIRE(opened);
    auto &master = master_of(**opened);

    // Deleting a Chord via EngravingObject * must run ~Chord() (destroying its owned Note)
    // and deallocate with sizeof(Chord), with EngravingObject at offset 0.
    Chord *chord = Factory::create_chord(master.dummy());
    CHECK((static_cast<const void *>(static_cast<const EngravingObject *>(chord))) == (static_cast<const void *>(chord)));
    Note *note = Factory::create_note(chord);
    chord->add(note);
    const EID note_eid = note->assign_new_eid();
    REQUIRE(master.eid_register()->item_from_eid(note_eid) == note);
    EngravingObject *chord_obj = chord;
    delete chord_obj;
    CHECK(master.eid_register()->item_from_eid(note_eid) == nullptr);

    // Deleting a VBox via EngravingItem * must run ~VBox() and deallocate with sizeof(VBox).
    EngravingItem *vbox_item = Factory::create_v_box(&master);
    delete vbox_item;

    // Deleting a MasterScore via Score * must dispatch to ~MasterScore() (destroying
    // owned excerpts) and deallocate with sizeof(MasterScore).
    auto *owned_master = new MasterScore(master.services());
    auto owned_excerpt = loia::make_box<Excerpt>(owned_master);
    owned_excerpt->set_excerpt_score(owned_master->create_score());
    Score *excerpt_score = owned_excerpt->excerpt_score();
    owned_master->add_excerpt(loia::move(owned_excerpt));
    Score *as_score = owned_master;
    REQUIRE(as_score->is_master());
    REQUIRE(Score::is_alive(as_score));
    REQUIRE(Score::is_alive(excerpt_score));
    delete as_score;
    CHECK(!Score::is_alive(as_score));
    CHECK(!Score::is_alive(excerpt_score));

    // Deleting a non-master Score via EngravingObject * must dispatch to ~Score()
    // and deallocate with sizeof(Score).
    Score *excerpt = new Score(&master, DefaultStyle::base_style());
    REQUIRE(excerpt != nullptr);
    REQUIRE(!excerpt->is_master());
    REQUIRE(Score::is_alive(excerpt));
    EngravingObject *excerpt_obj = excerpt;
    delete excerpt_obj;
    CHECK(!Score::is_alive(excerpt));

    // Null deletion through base pointer must be a no-op.
    EngravingObject *null_obj = nullptr;
    delete null_obj;
}

TEST("SegmentCompactElist/MultiWordBitmaskAndStaffShiftsAcross64TrackBoundary") {
    using namespace engrave::score;
    constexpr staff_idx_t score_staves = 24;
    constexpr staff_idx_t initial_staves = 20;
    loia::String mscx = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                        "<museScore version=\"5.00\"><Score><Division>480</Division>\n"
                        "<Part id=\"1\">";
    for (staff_idx_t s = 1; s <= score_staves; ++s) {
        mscx += loia::format("<Staff id=\"{}\"/>", s);
    }
    mscx += "<Instrument id=\"piano\"><trackName>Orchestra</trackName></Instrument></Part>\n";
    for (staff_idx_t s = 1; s <= score_staves; ++s) {
        mscx += loia::format("<Staff "
                             "id=\"{}\"><Measure><voice><Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></"
                             "Measure></Staff>\n",
                             s);
    }
    mscx += "</Score></museScore>";

    auto opened = g_engine->open(as_bytes(mscx));
    REQUIRE(opened);
    auto &master = master_of(**opened);
    Measure *measure = master.first_measure();
    REQUIRE(measure != nullptr);
    REQUIRE(master.nstaves() == score_staves);

    DeletePtr<Segment> seg(Factory::create_segment(measure, SegmentType::CHORD_REST, Fraction(0, 1)));
    REQUIRE(seg->ntracks() == score_staves * voices);
    for (staff_idx_t s = score_staves; s > initial_staves; --s) {
        seg->remove_staff(s - 1);
    }
    REQUIRE(seg->ntracks() == initial_staves * voices);
    CHECK(!seg->has_elements());
    CHECK(seg->elist().empty());
    CHECK(seg->pre_appended_items().empty());
    CHECK(seg->pre_appended_item(0) == nullptr);
    CHECK(seg->pre_appended_item(79) == nullptr);

    // Independent dense model to cross-check every bitmask/rank operation across word boundaries.
    auto expected = loia::Vec<EngravingItem *>::filled(initial_staves * voices, nullptr);

    auto verify_against_model = [&]() {
        REQUIRE(seg->ntracks() == expected.size());
        loia::Vec<EngravingItem *> expected_packed;
        for (track_idx_t t = 0; t < expected.size(); ++t) {
            CHECK(seg->element(t) == expected[t], "track={}", t);
            if (expected[t]) {
                CHECK(expected[t]->track() == t, "track={}", t);
                expected_packed.push_back(expected[t]);
            }
        }
        CHECK(seg->element(expected.size()) == nullptr);
        CHECK(seg->element(expected.size() + 64) == nullptr);
        CHECK(seg->has_elements() == !expected_packed.empty());

        const auto actual = seg->elist();
        REQUIRE(actual.size() == expected_packed.size());
        for (loia::usize i = 0; i < expected_packed.size(); ++i) {
            CHECK(actual[i] == expected_packed[i], "packed index={}", i);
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
            CHECK(seg->has_elements(s) == (first_on_staff != nullptr), "staff={}", s);
            CHECK(seg->first_element(s) == first_on_staff, "staff={}", s);
        }
        CHECK(!seg->has_elements(nstaves));
        CHECK(!seg->has_elements(engrave::base::nidx));
        CHECK(seg->first_element(nstaves) == nullptr);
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
    const loia::Array<track_idx_t, 9> populated_tracks{0, 3, 59, 60, 63, 64, 67, 68, 79};
    for (track_idx_t t : populated_tracks) {
        place_rest(t);
    }
    verify_against_model();

    // Check has_elements(min_track, max_track) across word boundaries and edge ranges.
    CHECK(seg->has_elements(0, 0));
    CHECK(!seg->has_elements(1, 2));
    CHECK(seg->has_elements(1, 3));
    CHECK(!seg->has_elements(4, 58));
    CHECK(seg->has_elements(58, 59));
    CHECK(!seg->has_elements(61, 62));
    CHECK(seg->has_elements(61, 63));
    CHECK(seg->has_elements(63, 64));
    CHECK(seg->has_elements(62, 65));
    CHECK(!seg->has_elements(65, 66));
    CHECK(!seg->has_elements(69, 78));
    CHECK(seg->has_elements(69, 79));
    CHECK(seg->has_elements(62, 100));
    CHECK(!seg->has_elements(80, 120));
    CHECK(!seg->has_elements(64, 63));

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
    loia::swap(expected[60], expected[65]);
    verify_against_model();

    seg->swap_elements(63, 64);
    loia::swap(expected[63], expected[64]);
    verify_against_model();

    // Insert staves at 0, 15, 16, 17 (crossing the 64-track word boundary).
    for (staff_idx_t insert_at : {staff_idx_t{0}, staff_idx_t{15}, staff_idx_t{16}, staff_idx_t{17}}) {
        seg->insert_staff(insert_at);
        for (voice_idx_t v = 0; v < voices; ++v) expected.insert(expected.begin() + insert_at * voices, nullptr);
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
        loia::Vec<EngravingItem *> reordered;
        reordered.reserve(expected.size());
        for (staff_idx_t i = 0; i < nstaves; ++i) {
            const staff_idx_t src = nstaves - 1 - i;
            dst.push_back(src);
            for (voice_idx_t v = 0; v < voices; ++v) {
                reordered.push_back(expected[src * voices + v]);
            }
        }
        seg->sort_staves(dst);
        expected = loia::move(reordered);
        verify_against_model();
    }

    // Shrink from 20 staves down to 16 staves (2 mask words -> 1 inline mask word),
    // then grow 16 -> 17 (1 inline word -> 2 heap words carrying bits 60..63), then shrink back 17 -> 16.
    for (int i = 0; i < 4; ++i) {
        seg->remove_staff(15);
        expected.erase(expected.begin() + 15 * voices, expected.begin() + 16 * voices);
        verify_against_model();
    }
    CHECK(seg->ntracks() == 64u);
    place_rest(60);
    place_rest(63);
    verify_against_model();

    seg->insert_staff(15);
    for (voice_idx_t v = 0; v < voices; ++v) expected.insert(expected.begin() + 15 * voices, nullptr);
    verify_against_model();
    CHECK(seg->ntracks() == 68u);

    seg->remove_staff(15);
    expected.erase(expected.begin() + 15 * voices, expected.begin() + 16 * voices);
    verify_against_model();
    CHECK(seg->ntracks() == 64u);
}

TEST("MeasureOps/RemoveMeasuresPreservesFirstKeySigAndRestoresFollowingTimeSig") {
    using namespace engrave::score;
    constexpr loia::StrView xml = R"(<?xml version="1.0" encoding="UTF-8"?>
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
        INFO("{}", last_index);
        auto opened = g_engine->open(as_bytes(xml));
        REQUIRE(opened, "{}", opened.error().message.c_str());
        auto &document = **opened;
        auto &master = master_of(document);
        REQUIRE(master.measures()->size() == 7u);

        const auto edited = document.edit(
            {loia::Vec<engrave::Op>::of(engrave::RemoveMeasures{engrave::MeasureIndex{4}, engrave::MeasureIndex{last_index}})});
        REQUIRE(edited, "{}", edited.error().message.c_str());
        REQUIRE(!edited->rejection, "{}", edited->rejection->error.message.c_str());

        const loia::usize expected_measures = last_index == 4 ? 6u : 5u;
        REQUIRE(master.measures()->size() == expected_measures);

        Staff *staff = master.staff(0);
        REQUIRE(staff != nullptr);

        // Bar 1 must remain in C major (no spurious G major key signature from the deleted range).
        Measure *bar1 = master.first_measure();
        REQUIRE(bar1 != nullptr);
        CHECK(staff->key(bar1->tick()) == Key::C);
        if (Segment *ks_seg = bar1->find_segment(SegmentType::KEY_SIG, bar1->tick())) {
            if (EngravingItem *ks_item = ks_seg->element(0)) {
                CHECK(to_key_sig(ks_item)->key() == Key::C);
            }
        }

        // Bar 3 must retain G major and bar 4 must retain 4/4.
        Measure *bar3 = bar1->next_measure()->next_measure();
        REQUIRE(bar3 != nullptr);
        CHECK(staff->key(bar3->tick()) == Key::G);
        Measure *bar4 = bar3->next_measure();
        REQUIRE(bar4 != nullptr);
        const TimeSig *bar4_ts = staff->time_sig(bar4->tick());
        REQUIRE(bar4_ts != nullptr);
        CHECK(bar4_ts->sig() == Fraction(4, 4));

        // The measure immediately following the deleted range must inherit the explicit 3/4 TimeSig.
        Measure *after = bar4->next_measure();
        REQUIRE(after != nullptr);
        CHECK(after->timesig() == Fraction(3, 4));
        Segment *after_ts_seg = after->find_segment(SegmentType::TIME_SIG, after->tick());
        REQUIRE(after_ts_seg != nullptr);
        TimeSig *after_ts = to_time_sig(after_ts_seg->element(0));
        REQUIRE(after_ts != nullptr);
        CHECK(after_ts->sig() == Fraction(3, 4));
        REQUIRE(staff->time_sig(after->tick()) != nullptr);
        CHECK(staff->time_sig(after->tick())->sig() == Fraction(3, 4));
    }
}

TEST("MeasureOps/SetTimeSigOnMeasureWithSectionBreakPreservesBreakAndFollowingMeter") {
    using namespace engrave::score;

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
        INFO("{}", tc.name);
        loia::String xml = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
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
        REQUIRE(opened, "{}", opened.error().message.c_str());
        auto &document = **opened;
        auto &master = master_of(document);
        REQUIRE(master.measures()->size() == (static_cast<loia::usize>(tc.total_bars)));

        const auto edited = document.edit({loia::Vec<engrave::Op>::of(engrave::SetTimeSig{engrave::MeasureIndex{tc.target_bar}, {3, 4}})});
        REQUIRE(edited, "{}", edited.error().message.c_str());
        REQUIRE(!edited->rejection, "{}", edited->rejection->error.message.c_str());

        // Rewriting one 4/4 measure into 3/4 splits it into two 3/4 measures.
        const loia::usize expected_bars = static_cast<loia::usize>(tc.total_bars + 1);
        REQUIRE(master.measures()->size() == expected_bars);

        loia::Vec<Measure *> bars;
        for (Measure *m = master.first_measure(); m; m = m->next_measure()) {
            bars.push_back(m);
        }
        REQUIRE(bars.size() == expected_bars);

        const loia::usize rewritten_first = static_cast<loia::usize>(tc.target_bar);
        const loia::usize rewritten_last = rewritten_first + 1;
        CHECK(bars[rewritten_first]->timesig() == Fraction(3, 4));
        CHECK(bars[rewritten_last]->timesig() == Fraction(3, 4));

        for (loia::usize i = 0; i < bars.size(); ++i) {
            if (i == rewritten_last) {
                CHECK(bars[i]->section_break());
                CHECK(bars[i]->section_break_element() != nullptr);
            } else {
                CHECK(!bars[i]->section_break());
            }
        }

        if (rewritten_last + 1 < bars.size()) {
            Measure *following = bars[rewritten_last + 1];
            CHECK(following->timesig() == Fraction(4, 4));
            Segment *ts_seg = following->find_segment(SegmentType::TIME_SIG, following->tick());
            REQUIRE(ts_seg != nullptr);
            TimeSig *ts = to_time_sig(ts_seg->element(0));
            REQUIRE(ts != nullptr);
            CHECK(ts->sig() == Fraction(4, 4));
            CHECK(!ts->generated());
            CHECK(!ts->show_courtesy_sig());
        }

        REQUIRE(document.render({.format = engrave::RenderFormat::SVG}));
    }
}

TEST("LayoutOwnership/BirthInvariantsAndLayoutDataOwnedTexts") {
    using namespace engrave::score;
    constexpr loia::StrView xml = R"(<?xml version="1.0" encoding="UTF-8"?>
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
    REQUIRE(opened, "{}", opened.error().message.c_str());
    auto &master = master_of(**opened);

    Segment *cr_seg = master.first_measure()->first(SegmentType::CHORD_REST);
    REQUIRE(cr_seg != nullptr);
    Chord *chord = to_chord(cr_seg->element(0));
    REQUIRE(chord != nullptr);
    REQUIRE(!chord->is_layout_owned());

    Articulation *slap = nullptr;
    Tapping *tapping = nullptr;
    for (Articulation *art : chord->articulations()) {
        if (art->is_tapping()) {
            tapping = to_tapping(art);
        } else {
            slap = art;
        }
    }
    REQUIRE(slap != nullptr);
    REQUIRE(tapping != nullptr);
    CHECK(slap->text() == nullptr);
    CHECK(tapping->text() == nullptr);

    // clone_layout marks the entire cloned subtree layout-owned at birth without entering Score/Dummy ownership lists.
    const loia::usize owned_before = master.owned_children().size();
    const loia::usize dummy_before = master.dummy()->owned().size();
    {
        OwnedPtr<Chord> layout_clone(chord->clone_layout());
        REQUIRE(layout_clone.get() != nullptr);
        CHECK(layout_clone->is_layout_owned());
        REQUIRE(layout_clone->notes().size() == 1u);
        CHECK(layout_clone->notes().front()->is_layout_owned());
        REQUIRE(layout_clone->notes().front()->accidental() != nullptr);
        CHECK(layout_clone->notes().front()->accidental()->is_layout_owned());
        for (Articulation *art : layout_clone->articulations()) {
            CHECK(art->is_layout_owned());
        }
        CHECK(master.owned_children().size() == owned_before);
        CHECK(master.dummy()->owned().size() == dummy_before);
    }

    // ScopedLayoutAllocation + Page/System inherent layout ownership at birth.
    {
        OwnedPtr<Page> page(Factory::create_page(&master));
        CHECK(page->is_layout_owned());
        OwnedPtr<Text> header(Factory::create_text(page.get(), TextStyleType::HEADER));
        CHECK(header->is_layout_owned());
        CHECK(master.owned_children().size() == owned_before);
        CHECK(master.dummy()->owned().size() == dummy_before);
    }

    // Layout creates Articulation::text and Tapping::text inside LayoutData as layout-owned children;
    // clearing LayoutDataStore tears them down cleanly.
    master.mut_style().set(Sid::RH_TAPPING_SYMBOL_NORMAL_STAVE, RHTappingSymbol::T);
    REQUIRE((*opened)->render({.format = engrave::RenderFormat::SVG}));
    REQUIRE(slap->text() != nullptr);
    CHECK(slap->text()->is_layout_owned());
    REQUIRE(tapping->text() != nullptr);
    CHECK(tapping->text()->is_layout_owned());

    master.layout_data_store()->clear();
    CHECK(slap->text() == nullptr);
    CHECK(tapping->text() == nullptr);
}

TEST("LayoutDataStore/SystemTeardownAndMovedFromMStyleStaySafe") {
    using namespace engrave::score;

    // Moved-from MStyle remains readable, copyable, and writable against defaults.
    {
        MStyle src;
        src.set(Sid::STAFF_DISTANCE, Spatium(9.5));
        MStyle dst(loia::move(src));
        CHECK_NEAR(dst.style_s(Sid::STAFF_DISTANCE).val(), 9.5, 1e-9);
        CHECK(!src.has_explicit_value(Sid::STAFF_DISTANCE));
        CHECK(src.revision() != dst.revision());
        MStyle copy_of_moved(src);
        CHECK(!copy_of_moved.has_explicit_value(Sid::STAFF_DISTANCE));
        src.set(Sid::STAFF_DISTANCE, Spatium(7.25));
        CHECK_NEAR(src.style_s(Sid::STAFF_DISTANCE).val(), 7.25, 1e-9);
        CHECK_NEAR(dst.style_s(Sid::STAFF_DISTANCE).val(), 9.5, 1e-9);
    }

    // Deleting a System outside full store teardown must clear staves_ before destroying staff_owners_.
    {
        auto opened = g_engine->open(write470_fixture());
        REQUIRE(opened);
        auto &master = master_of(**opened);
        OwnedPtr<System> sys(Factory::create_system(&master));
        SysStaff *ss = sys->insert_staff(0);
        REQUIRE(ss != nullptr);
        InstrumentName *name = Factory::create_instrument_name(sys.get());
        ss->add_instrument_name(name);
        (void) sys->mutldata();
        (void) name->mutldata();
        sys.reset();
    }
}
