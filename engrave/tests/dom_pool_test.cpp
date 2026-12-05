/* SPDX-License-Identifier: GPL-3.0-only */

#include <array>
#include <cstdint>
#include <stdexcept>

#include <loia/hash_map.h>
#include <loia/vec.h>

#include "engraving/dom/beam.h"
#include "engraving/dom/chord.h"
#include "engraving/dom/domid.h"
#include "engraving/dom/dummyparent.h"
#include "engraving/dom/excerpt.h"
#include "engraving/dom/factory.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/mmrest.h"
#include "engraving/dom/note.h"
#include "engraving/dom/page.h"
#include "engraving/dom/part.h"
#include "engraving/dom/rest.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/slur.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/stafftext.h"
#include "engraving/dom/system.h"
#include "engraving/dom/tie.h"
#include "engraving/infrastructure/dompoolstore.h"
#include "engraving/infrastructure/eidregister.h"
#include "engraving/infrastructure/linkgrouppool.h"
#include "engraving/infrastructure/sourcehandle.h"
#include "engraving/infrastructure/typeddompool.h"
#include "engraving/rendering/score/layoutdatastore.h"
#include "read_test_fixture.h"

using namespace read_test;
using namespace mu::engraving;

namespace {

struct PoolItem {
    uint64_t value = 0;
    uint64_t tag = 0;

    explicit PoolItem(uint64_t v, uint64_t t = 0) noexcept : value(v), tag(t) {}
};

struct ThrowingPoolItem {
    uint64_t value = 0;

    ThrowingPoolItem(uint64_t v, bool fail) : value(v) {
        if (fail) throw std::runtime_error("pool construction failed");
    }
};

struct ReentrantPoolItem;
using ReentrantPool = TypedDomPool<ReentrantPoolItem, 16>;

struct ReentrantPoolState {
    ReentrantPool *pool = nullptr;
    DomId dying_id{};
    bool dying_visible_in_dtor = true;
    bool released_in_dtor = true;
    unsigned destroyed = 0;
    loia::Vec<loia::Pair<DomId, ReentrantPoolItem *>> spawned;
};

struct ReentrantPoolItem {
    ReentrantPoolState *state = nullptr;
    bool spawn_on_dtor = false;

    ReentrantPoolItem(ReentrantPoolState *s, bool spawn) noexcept : state(s), spawn_on_dtor(spawn) {}

    ~ReentrantPoolItem() noexcept {
        ++state->destroyed;
        if (!spawn_on_dtor) return;
        state->dying_visible_in_dtor = (state->pool->get(state->dying_id) != nullptr);
        state->released_in_dtor = state->pool->release_all_chunks();
        for (int i = 0; i < 40; ++i) {
            state->spawned.push_back(state->pool->emplace(state, false));
        }
    }
};

} // namespace

TEST(DomPool, DomIdAndDomHandlePackingUpcastDowncastAndHash) {
    DomId null_id{};
    EXPECT_TRUE(null_id.is_null());
    EXPECT_FALSE(static_cast<bool>(null_id));

    const DomId packed = DomId::make(42u, 0x00ABCDEFull, ElementType::NOTE);
    EXPECT_FALSE(packed.is_null());
    EXPECT_TRUE(static_cast<bool>(packed));
    EXPECT_EQ(packed.slot, 42u);
    EXPECT_EQ(packed.index(), 41u);
    EXPECT_EQ(packed.generation(), 0x00ABCDEFull);
    EXPECT_EQ(packed.type(), ElementType::NOTE);

    const NoteId note_h{packed};
    const ItemId item_h = note_h;
    const ObjectId obj_h = item_h;
    EXPECT_EQ(obj_h.id, packed);
    EXPECT_EQ(obj_h.as<EngravingItem>(), item_h);
    EXPECT_EQ(item_h.as<Note>(), note_h);

    const ChordId chord_h{DomId::make(7u, 3u, ElementType::CHORD)};
    const ChordRestId cr_h = chord_h;
    EXPECT_EQ(cr_h.id, chord_h.id);
    EXPECT_EQ(cr_h.as<Chord>(), chord_h);

    const TieId tie_h{DomId::make(2u, 1u, ElementType::TIE)};
    const SpannerId span_h = tie_h;
    EXPECT_EQ(span_h.id, tie_h.id);

    const MeasureId meas_h{DomId::make(9u, 5u, ElementType::MEASURE)};
    const MeasureBaseId mb_h = meas_h;
    EXPECT_EQ(mb_h.id, meas_h.id);

    const DomId smaller = DomId::make(1u, 1u, ElementType::NOTE);
    const DomId larger = DomId::make(2u, 1u, ElementType::NOTE);
    EXPECT_LT(smaller, larger);
    EXPECT_NE(smaller, larger);

    loia::HashMap<DomId, uint32_t> id_map;
    id_map.emplace(packed, 100u);
    id_map.emplace(smaller, 200u);
    EXPECT_EQ(id_map.find(packed)->second, 100u);
    EXPECT_EQ(id_map.find(smaller)->second, 200u);

    loia::HashMap<NoteId, uint32_t> handle_map;
    handle_map.emplace(note_h, 77u);
    EXPECT_EQ(handle_map.find(note_h)->second, 77u);
}

TEST(DomPool, TypedDomPoolPointerStabilityReuseGenerationAndSaturation) {
    TypedDomPool<PoolItem, 16> pool(ElementType::NOTE);
    constexpr size_t count = 250;
    loia::Vec<loia::Pair<DomId, PoolItem *>> items;
    items.reserve(count);

    for (size_t i = 0; i < count; ++i) {
        auto pair = pool.emplace(i * 10u, i);
        EXPECT_EQ(pair.first.type(), ElementType::NOTE);
        EXPECT_EQ(pair.first.generation(), 1u);
        EXPECT_EQ(pair.first.index(), static_cast<uint32_t>(i));
        items.push_back(pair);
    }
    EXPECT_EQ(pool.live_count(), count);
    EXPECT_EQ(pool.chunk_count(), (count + 15u) / 16u);

    // Every pointer allocated before growth must stay at its exact address and value.
    for (size_t i = 0; i < count; ++i) {
        PoolItem *resolved = pool.get(items[i].first);
        ASSERT_EQ(resolved, items[i].second);
        EXPECT_EQ(resolved->value, i * 10u);
        EXPECT_EQ(resolved->tag, i);
    }

    // Wrong ElementType tag in DomId is rejected.
    const DomId wrong_type = DomId::make(items[0].first.slot, items[0].first.generation(), ElementType::CHORD);
    EXPECT_EQ(pool.get(wrong_type), nullptr);

    // Destroy slot 5 -> stale handle rejected; reuse bumps generation to 2 at the same address.
    const auto [old_id, old_ptr] = items[5];
    pool.destroy(old_ptr, old_id.index());
    EXPECT_EQ(pool.live_count(), count - 1);
    EXPECT_EQ(pool.get(old_id), nullptr);

    const auto [reused_id, reused_ptr] = pool.emplace(9999u, 5u);
    EXPECT_EQ(reused_ptr, old_ptr);
    EXPECT_EQ(reused_id.index(), old_id.index());
    EXPECT_EQ(reused_id.generation(), 2u);
    EXPECT_EQ(pool.get(old_id), nullptr);
    EXPECT_EQ(pool.get(reused_id), reused_ptr);
    items[5] = {reused_id, reused_ptr};

    // 24-bit generation saturation: destroying a slot at 0x00FFFFFF must NEVER recycle it.
    const auto [sat_orig_id, sat_ptr] = items[12];
    pool.set_generation_for_test(sat_orig_id.index(), DomId::max_generation);
    const DomId sat_id = DomId::make(sat_orig_id.slot, DomId::max_generation, ElementType::NOTE);
    ASSERT_EQ(pool.get(sat_id), sat_ptr);
    pool.destroy(sat_ptr, sat_id.index());
    EXPECT_EQ(pool.get(sat_id), nullptr);

    const auto [after_sat_id, after_sat_ptr] = pool.emplace(12345u, 999u);
    EXPECT_NE(after_sat_id.index(), sat_id.index());
    EXPECT_NE(after_sat_ptr, sat_ptr);
    EXPECT_EQ(after_sat_id.index(), static_cast<uint32_t>(count));
    EXPECT_EQ(after_sat_id.generation(), 1u);
    items[12] = {after_sat_id, after_sat_ptr};

    // for_each_live visits every live slot exactly once.
    size_t visited = 0;
    pool.for_each_live([&](DomId id, PoolItem &item) {
        EXPECT_EQ(pool.get(id), &item);
        ++visited;
    });
    EXPECT_EQ(visited, count);

    for (const auto &[id, ptr] : items) {
        pool.destroy(ptr, id.index());
    }
    EXPECT_TRUE(pool.empty());
    EXPECT_TRUE(pool.release_all_chunks());
    EXPECT_EQ(pool.chunk_count(), 0u);
}

TEST(DomPool, TypedDomPoolExceptionSafetyAndReentrantDtor) {
    {
        TypedDomPool<ThrowingPoolItem, 8> pool(ElementType::TEXT);
        EXPECT_THROW(pool.emplace(1u, true), std::runtime_error);
        EXPECT_TRUE(pool.empty());
        const auto [id0, ptr0] = pool.emplace(10u, false);
        EXPECT_EQ(id0.index(), 0u);
        EXPECT_EQ(id0.generation(), 1u);
        EXPECT_EQ(ptr0->value, 10u);
        pool.destroy(ptr0, id0.index());
        EXPECT_THROW(pool.emplace(2u, true), std::runtime_error);
        EXPECT_TRUE(pool.empty());
        const auto [id1, ptr1] = pool.emplace(20u, false);
        EXPECT_EQ(id1.index(), 0u);
        EXPECT_EQ(id1.generation(), 2u);
        EXPECT_EQ(ptr1, ptr0);
        pool.destroy(ptr1, id1.index());
    }

    {
        ReentrantPoolState state{};
        ReentrantPool pool(ElementType::CHORD);
        state.pool = &pool;
        const auto [id, ptr] = pool.emplace(&state, true);
        state.dying_id = id;
        pool.destroy(ptr, id.index());

        EXPECT_FALSE(state.dying_visible_in_dtor);
        EXPECT_FALSE(state.released_in_dtor);
        EXPECT_EQ(state.destroyed, 1u);
        ASSERT_EQ(state.spawned.size(), 40u);
        // None of the re-entrant allocations may reuse the still-destroying slot 0.
        for (const auto &[sid, sptr] : state.spawned) {
            EXPECT_NE(sid.index(), id.index());
            EXPECT_EQ(pool.get(sid), sptr);
        }
        // Only after ~T() returns is slot 0 published to the free list with bumped generation.
        const auto [next_id, next_ptr] = pool.emplace(&state, false);
        EXPECT_EQ(next_id.index(), id.index());
        EXPECT_EQ(next_id.generation(), 2u);
        EXPECT_EQ(next_ptr, ptr);

        pool.destroy(next_ptr, next_id.index());
        for (const auto &[sid, sptr] : state.spawned) {
            pool.destroy(sptr, sid.index());
        }
        EXPECT_TRUE(pool.empty());
        EXPECT_TRUE(pool.release_all_chunks());
    }
}

TEST(DomPool, ScoreExcerptAndLayoutPoolsResolveConcreteAndBaseHandles) {
    constexpr std::string_view xml = R"(<?xml version="1.0" encoding="UTF-8"?>
<museScore version="4.70"><Score><Division>480</Division>
<Part id="1"><Staff id="1"/><Instrument id="piano"><trackName>Piano</trackName></Instrument></Part>
<Staff id="1">
  <Measure><voice>
    <TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
    <Spanner type="Slur"><Slur></Slur><next><location><fractions>1/4</fractions></location></next></Spanner>
    <Chord>
      <durationType>eighth</durationType>
      <Note><pitch>60</pitch><tpc>14</tpc><Spanner type="Tie"><Tie/><next><location><fractions>1/8</fractions></location></next></Spanner></Note>
    </Chord>
    <Chord>
      <durationType>eighth</durationType>
      <Note><pitch>60</pitch><tpc>14</tpc><Spanner type="Tie"><prev><location><fractions>-1/8</fractions></location></prev></Spanner></Note>
    </Chord>
    <Spanner type="Slur"><prev><location><fractions>-1/4</fractions></location></prev></Spanner>
    <Rest><durationType>half</durationType></Rest>
    <Rest><durationType>quarter</durationType></Rest>
  </voice></Measure>
  <Measure><voice><Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></Measure>
  <Measure><voice><Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></Measure>
</Staff></Score></museScore>)";

    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);
    DomPoolStore *authored = master.dom_pool();
    ASSERT_NE(authored, nullptr);
    EXPECT_GT(authored->total_live(), 0u);

    // Authored objects live in MasterScore::dom_pool_ and resolve via concrete and base handles.
    Measure *m1 = master.first_measure();
    ASSERT_NE(m1, nullptr);
    EXPECT_EQ(m1->pool_kind(), EngravingObject::PoolKind::AuthoredPool);
    EXPECT_EQ(authored->get(MeasureId{m1->dom_id()}), m1);
    EXPECT_EQ(authored->get(MeasureBaseId{m1->dom_id()}), m1);
    EXPECT_EQ(authored->get(ItemId{m1->dom_id()}), m1);
    EXPECT_EQ(authored->get(ObjectId{m1->dom_id()}), m1);
    EXPECT_EQ(authored->get(NoteId{m1->dom_id()}), nullptr);

    Segment *cr_seg = m1->first(SegmentType::CHORD_REST);
    ASSERT_NE(cr_seg, nullptr);
    EXPECT_EQ(cr_seg->pool_kind(), EngravingObject::PoolKind::AuthoredPool);
    EXPECT_EQ(authored->get(SegmentId{cr_seg->dom_id()}), cr_seg);

    Chord *chord = to_chord(cr_seg->element(0));
    ASSERT_NE(chord, nullptr);
    EXPECT_EQ(chord->pool_kind(), EngravingObject::PoolKind::AuthoredPool);
    EXPECT_EQ(authored->get(ChordId{chord->dom_id()}), chord);
    EXPECT_EQ(authored->get(ChordRestId{chord->dom_id()}), chord);

    Note *note = chord->up_note();
    ASSERT_NE(note, nullptr);
    EXPECT_EQ(note->pool_kind(), EngravingObject::PoolKind::AuthoredPool);
    EXPECT_EQ(authored->get(NoteId{note->dom_id()}), note);

    Tie *tie = note->tie_for();
    ASSERT_NE(tie, nullptr);
    EXPECT_EQ(tie->pool_kind(), EngravingObject::PoolKind::AuthoredPool);
    EXPECT_EQ(authored->get(TieId{tie->dom_id()}), tie);
    EXPECT_EQ(authored->get(SpannerId{tie->dom_id()}), tie);

    Part *part = master.parts().front();
    ASSERT_NE(part, nullptr);
    EXPECT_EQ(part->pool_kind(), EngravingObject::PoolKind::AuthoredPool);
    EXPECT_EQ(authored->get(PartId{part->dom_id()}), part);
    EXPECT_EQ(authored->get(ObjectId{part->dom_id()}), part);
    EXPECT_EQ(authored->get(ItemId{part->dom_id()}), nullptr);

    Staff *staff = master.staff(0);
    ASSERT_NE(staff, nullptr);
    EXPECT_EQ(staff->pool_kind(), EngravingObject::PoolKind::AuthoredPool);
    EXPECT_EQ(authored->get(StaffId{staff->dom_id()}), staff);

    // Cloning must assign a fresh DomId rather than copying the source's pool identity.
    {
        OwnedPtr<Chord> authored_clone(chord->clone());
        ASSERT_NE(authored_clone.get(), nullptr);
        EXPECT_EQ(authored_clone->pool_kind(), EngravingObject::PoolKind::AuthoredPool);
        EXPECT_NE(authored_clone->dom_id(), chord->dom_id());
        const ChordId clone_id{authored_clone->dom_id()};
        const NoteId clone_note_id{authored_clone->up_note()->dom_id()};
        EXPECT_EQ(authored->get(clone_id), authored_clone.get());
        EXPECT_EQ(authored->get(clone_note_id), authored_clone->up_note());
        authored_clone.reset();
        EXPECT_EQ(authored->get(clone_id), nullptr);
        EXPECT_EQ(authored->get(clone_note_id), nullptr);
    }

    // Layout items live in LayoutDataStore::dom_pool() (PoolKind::LayoutPool).
    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
    auto *lds = master.layout_data_store();
    ASSERT_NE(lds, nullptr);
    const DomPoolStore &layout_pool = lds->dom_pool();
    EXPECT_GT(layout_pool.total_live(), 0u);

    ASSERT_FALSE(master.pages().empty());
    Page *page = master.pages().front();
    EXPECT_EQ(page->pool_kind(), EngravingObject::PoolKind::LayoutPool);
    EXPECT_EQ(layout_pool.get(DomHandle<Page>{page->dom_id()}), page);
    EXPECT_EQ(authored->get(DomHandle<Page>{page->dom_id()}), nullptr);

    ASSERT_FALSE(master.systems().empty());
    System *sys = master.systems().front();
    EXPECT_EQ(sys->pool_kind(), EngravingObject::PoolKind::LayoutPool);
    EXPECT_EQ(layout_pool.get(DomHandle<System>{sys->dom_id()}), sys);

    ASSERT_FALSE(lds->score_output().beams.empty());
    Beam *beam = lds->score_output().beams.front();
    EXPECT_EQ(beam->pool_kind(), EngravingObject::PoolKind::LayoutPool);
    EXPECT_EQ(layout_pool.get(BeamId{beam->dom_id()}), beam);

    // clone_layout places the cloned subtree in LayoutPool.
    {
        OwnedPtr<Chord> layout_clone(chord->clone_layout());
        ASSERT_NE(layout_clone.get(), nullptr);
        EXPECT_EQ(layout_clone->pool_kind(), EngravingObject::PoolKind::LayoutPool);
        EXPECT_EQ(layout_clone->up_note()->pool_kind(), EngravingObject::PoolKind::LayoutPool);
        const ChordId lc_id{layout_clone->dom_id()};
        EXPECT_EQ(layout_pool.get(lc_id), layout_clone.get());
        layout_clone.reset();
        EXPECT_EQ(layout_pool.get(lc_id), nullptr);
    }

    // Generate an excerpt: its authored DOM shares MasterScore::dom_pool_, while its layout pool is separate.
    const auto outline = document.outline();
    ASSERT_TRUE(outline);
    ASSERT_TRUE(
        document.edit({loia::Vec<engrave::Op>::of(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(outline->parts.front().id)})}));
    ASSERT_EQ(master.excerpts().size(), 1u);
    Score *excerpt = master.excerpts().front()->excerpt_score();
    ASSERT_NE(excerpt, nullptr);
    EXPECT_EQ(excerpt->dom_pool(), authored);
    Measure *ex_m1 = excerpt->first_measure();
    ASSERT_NE(ex_m1, nullptr);
    EXPECT_EQ(ex_m1->pool_kind(), EngravingObject::PoolKind::AuthoredPool);
    EXPECT_EQ(authored->get(MeasureId{ex_m1->dom_id()}), ex_m1);

    excerpt->ensure_layout();
    auto *ex_lds = excerpt->layout_data_store();
    ASSERT_NE(ex_lds, nullptr);
    EXPECT_GT(ex_lds->dom_pool().total_live(), 0u);
    // Excerpt enables CREATE_MULTI_MEASURE_RESTS -> check MMRest resolves via RestId (non-leaf base).
    bool found_mmrest = false;
    for (Measure *m = excerpt->first_measure(); m; m = m->next_measure()) {
        if (Measure *mmr = m->mm_rest()) {
            EXPECT_EQ(mmr->pool_kind(), EngravingObject::PoolKind::LayoutPool);
            EXPECT_EQ(ex_lds->dom_pool().get(MeasureId{mmr->dom_id()}), mmr);
            for (Segment *seg = mmr->first(SegmentType::CHORD_REST); seg; seg = seg->next(SegmentType::CHORD_REST)) {
                for (EngravingItem *el : seg->elist()) {
                    if (el && el->is_mm_rest()) {
                        found_mmrest = true;
                        EXPECT_EQ(el->pool_kind(), EngravingObject::PoolKind::LayoutPool);
                        EXPECT_EQ(ex_lds->dom_pool().get(RestId{el->dom_id()}), to_rest(el));
                        EXPECT_EQ(ex_lds->dom_pool().get(ChordRestId{el->dom_id()}), to_chord_rest(el));
                    }
                }
            }
        }
    }
    EXPECT_TRUE(found_mmrest);

    // Clearing LayoutDataStore drains all layout-owned DOM objects back to 0 live.
    lds->clear();
    EXPECT_EQ(lds->dom_pool().total_live(), 0u);
    ex_lds->clear();
    EXPECT_EQ(ex_lds->dom_pool().total_live(), 0u);
}

TEST(DomPool, SourceHandleReuseRejectsStaleAndClearsEidMetadata) {
    static_assert(sizeof(SourceHandle) == 16 && alignof(SourceHandle) == 8);
    static_assert(sizeof(EngravingObject) == 48);
    static_assert(sizeof(void *) != 8 || sizeof(EngravingItem) == 136);
    static_assert(sizeof(void *) != 8 || sizeof(Segment) == 360);

    constexpr std::string_view xml = R"(<?xml version="1.0" encoding="UTF-8"?>
<museScore version="4.70"><Score><Division>480</Division>
<Part id="1"><Staff id="1"/><Instrument id="piano"><trackName>Piano</trackName></Instrument></Part>
<Staff id="1">
  <Measure><voice>
    <TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
    <Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
    <Rest><durationType>half</durationType></Rest>
    <Rest><durationType>quarter</durationType></Rest>
  </voice></Measure>
</Staff></Score></museScore>)";

    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);
    auto &registry = *master.eid_register();

    // MasterScore itself is tracked via ElementType::SCORE side slot without polluting pooled DOM types.
    const SourceHandle master_handle = master.source_handle();
    ASSERT_TRUE(master_handle.valid());
    ASSERT_TRUE(static_cast<bool>(master_handle));
    EXPECT_EQ(master_handle.document, master.document_id());
    EXPECT_EQ(master_handle.id.type(), ElementType::SCORE);
    EXPECT_EQ(registry.item_from_handle(master_handle), &master);
    EXPECT_EQ(registry.live_item(master_handle), &master);

    // Unenrolled AuthoredPool and LayoutPool clones have invalid source_handle() until enrolled.
    Chord *chord = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    ASSERT_NE(chord, nullptr);
    Note *note = chord->up_note();
    ASSERT_NE(note, nullptr);

    {
        OwnedPtr<Note> layout_note(note->clone_layout());
        EXPECT_EQ(layout_note->pool_kind(), EngravingObject::PoolKind::LayoutPool);
        EXPECT_FALSE(layout_note->source_handle().valid());
    }

    Note *first = note->clone();
    first->set_ownership_parent(master.dummy());
    ASSERT_EQ(first->pool_kind(), EngravingObject::PoolKind::AuthoredPool);
    EXPECT_FALSE(first->source_handle().valid());

    const EID first_eid = first->assign_new_eid();
    registry.set_live(*first, true);
    registry.publish(*first, true);

    const SourceHandle first_handle = first->source_handle();
    ASSERT_TRUE(first_handle.valid());
    EXPECT_EQ(first_handle.document, master.document_id());
    EXPECT_EQ(first_handle.id, first->dom_id());
    EXPECT_EQ(registry.item_from_handle(first_handle), first);
    EXPECT_EQ(registry.live_item(first_handle), first);
    EXPECT_TRUE(registry.published(first_handle));
    EXPECT_EQ(registry.item_from_eid(first_eid), first);

    loia::HashMap<SourceHandle, uint32_t> handle_map;
    handle_map.emplace(first_handle, 7u);
    EXPECT_EQ(handle_map.find(first_handle)->second, 7u);

    const DomId first_dom_id = first->dom_id();
    delete first;

    // Destroyed object's handle and EID are immediately invalid.
    EXPECT_EQ(registry.item_from_handle(first_handle), nullptr);
    EXPECT_EQ(registry.live_item(first_handle), nullptr);
    EXPECT_FALSE(registry.published(first_handle));
    EXPECT_EQ(registry.item_from_eid(first_eid), nullptr);

    // Next Note allocation reuses the exact freed pool slot with generation + 1.
    Note *reused = note->clone();
    reused->set_ownership_parent(master.dummy());
    ASSERT_EQ(reused->pool_kind(), EngravingObject::PoolKind::AuthoredPool);
    EXPECT_EQ(reused->dom_id().slot, first_dom_id.slot);
    EXPECT_EQ(reused->dom_id().type(), first_dom_id.type());
    EXPECT_EQ(reused->dom_id().generation(), first_dom_id.generation() + 1u);

    // Reused slot must inherit ZERO stale EID / live / published metadata before or after enroll.
    EXPECT_FALSE(reused->source_handle().valid());
    EXPECT_FALSE(reused->eid().is_valid());
    EXPECT_EQ(registry.item_from_handle(first_handle), nullptr);

    const SourceHandle reused_handle = registry.enroll(*reused);
    ASSERT_TRUE(reused_handle.valid());
    EXPECT_NE(reused_handle, first_handle);
    EXPECT_EQ(reused_handle.id, reused->dom_id());
    EXPECT_EQ(reused->source_handle(), reused_handle);
    EXPECT_FALSE(reused->eid().is_valid());
    EXPECT_EQ(registry.live_item(reused_handle), nullptr);
    EXPECT_FALSE(registry.published(reused_handle));
    EXPECT_EQ(registry.item_from_handle(reused_handle), reused);
    EXPECT_EQ(registry.item_from_handle(first_handle), nullptr);

    delete reused;
    EXPECT_EQ(registry.item_from_handle(reused_handle), nullptr);
}

TEST(DomPool, LinkGroupPoolCreateAddRemoveMergeMainElementAndZeroLeaks) {
    constexpr std::string_view xml = R"(<?xml version="1.0" encoding="UTF-8"?>
<museScore version="4.70"><Score><Division>480</Division>
<Part id="1"><Staff id="1"/><Instrument id="piano"><trackName>Piano</trackName></Instrument></Part>
<Staff id="1">
  <Measure><voice>
    <TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
    <Rest><durationType>measure</durationType><duration>4/4</duration></Rest>
  </voice></Measure>
  <Measure><voice>
    <Rest><durationType>measure</durationType><duration>4/4</duration></Rest>
  </voice></Measure>
</Staff></Score></museScore>)";

    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);
    LinkGroupPool *pool = master.link_pool();
    ASSERT_NE(pool, nullptr);

    const auto outline = document.outline();
    ASSERT_TRUE(outline);
    ASSERT_TRUE(
        document.edit({loia::Vec<engrave::Op>::of(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(outline->parts.front().id)})}));
    ASSERT_EQ(master.excerpts().size(), 1u);
    Score *excerpt = master.excerpts().front()->excerpt_score();
    ASSERT_NE(excerpt, nullptr);
    EXPECT_EQ(excerpt->link_pool(), pool);

    const uint32_t baseline_groups = pool->live_group_count();
    EXPECT_GT(baseline_groups, 0u);

    // Create two independent link groups, verify group-id reuse, merge, unlink, and copy non-aliasing.
    Measure *m1 = master.first_measure();
    Measure *m2 = m1->next_measure();
    Measure *ex_m1 = excerpt->first_measure();
    ASSERT_TRUE(m1 && m2 && ex_m1);

    StaffText *a = Factory::create_staff_text(m1->first(SegmentType::CHORD_REST));
    StaffText *b = Factory::create_staff_text(ex_m1->first(SegmentType::CHORD_REST));
    StaffText *c = Factory::create_staff_text(m2->first(SegmentType::CHORD_REST));
    StaffText *d = Factory::create_staff_text(ex_m1->first(SegmentType::CHORD_REST));
    for (StaffText *t : {a, b, c, d}) t->set_track(0);

    // Group 1: link master (a) onto excerpt (b) -> master still wins main_element().
    a->link_to(b);
    const uint32_t gid1 = a->link_group_id();
    EXPECT_NE(gid1, 0u);
    EXPECT_EQ(b->link_group_id(), gid1);
    EXPECT_EQ(pool->live_group_count(), baseline_groups + 1u);
    EXPECT_TRUE(a->is_linked(b));
    EXPECT_FALSE(a->is_linked()); // a is main_element -> is_linked(nullptr) is false
    EXPECT_TRUE(b->is_linked());  // b is non-main -> is_linked(nullptr) is true
    EXPECT_EQ(a->main_linked_element(), a);
    EXPECT_EQ(b->main_linked_element(), a);

    // Copy constructor must never alias the source's link_group_id_.
    OwnedPtr<StaffText> unlinked_copy(a->clone());
    EXPECT_EQ(unlinked_copy->link_group_id(), 0u);
    EXPECT_FALSE(unlinked_copy->has_links());
    EXPECT_FALSE(unlinked_copy->is_linked(a));

    // Group 2: c <-> d, then merge Group 2 into Group 1.
    d->link_to(c);
    const uint32_t gid2 = c->link_group_id();
    EXPECT_NE(gid2, 0u);
    EXPECT_NE(gid2, gid1);
    EXPECT_EQ(pool->live_group_count(), baseline_groups + 2u);

    const uint32_t merged = pool->merge_groups(gid1, gid2);
    EXPECT_EQ(merged, gid1);
    EXPECT_EQ(pool->live_group_count(), baseline_groups + 1u);
    EXPECT_EQ(a->link_count(), 4u);
    for (StaffText *t : {a, b, c, d}) EXPECT_EQ(t->link_group_id(), gid1);

    // Safe iteration while unlinking every peer collapses the group cleanly when <= 1 remains.
    for (EngravingObject *peer : a->link_list_for_edit()) {
        if (peer != a) peer->unlink();
    }
    EXPECT_EQ(a->link_group_id(), 0u);
    EXPECT_FALSE(a->has_links());
    EXPECT_EQ(pool->live_group_count(), baseline_groups);

    // Next created group reuses a freed slot id.
    b->link_to(a);
    const uint32_t reused_gid = a->link_group_id();
    EXPECT_TRUE(reused_gid == gid1 || reused_gid == gid2);
    EXPECT_EQ(pool->live_group_count(), baseline_groups + 1u);

    // Deleting one member of a 2-member group frees the group and clears the survivor.
    delete b;
    EXPECT_EQ(a->link_group_id(), 0u);
    EXPECT_FALSE(a->has_links());
    EXPECT_EQ(pool->live_group_count(), baseline_groups);
    delete a;
    delete c;
    delete d;

    // MMRest main_element() ordering:
    // 1) first measure of MMRest (has_mm_rest() == true)
    // 2) MMRest measure itself (is_mm_rest() == true)
    // 3) subsequent measure of MMRest (has_mm_rest() == false)
    Measure *mmr_measure = Factory::create_measure(&master);
    mmr_measure->set_tick(m1->tick());
    mmr_measure->set_ticks(m1->ticks() + m2->ticks());
    mmr_measure->set_mm_rest_count(2);
    m1->mutldata()->mm_rest = mmr_measure;

    Segment *s_first = m1->first(SegmentType::CHORD_REST);
    Segment *s_second = m2->first(SegmentType::CHORD_REST);
    Segment *s_mmr = mmr_measure->ensure_segment_r(SegmentType::CHORD_REST, Fraction(0, 1));
    StaffText *t_first = Factory::create_staff_text(s_first);
    StaffText *t_second = Factory::create_staff_text(s_second);
    StaffText *t_mmr = Factory::create_staff_text(s_mmr);
    for (StaffText *t : {t_first, t_second, t_mmr}) t->set_track(0);

    // Same tick (m1 and mmr_measure at tick 0) with CREATE_MULTI_MEASURE_RESTS enabled: first measure wins over MMRest.
    master.style().set(Sid::CREATE_MULTI_MEASURE_RESTS, true);
    t_first->link_to(t_mmr);
    EXPECT_EQ(t_mmr->main_linked_element(), t_first);
    t_first->unlink();

    // MMRest vs subsequent measure at the same item tick (rtick = m1->ticks() on mmr_measure):
    // MMRest wins when CREATE_MULTI_MEASURE_RESTS is enabled, loses when disabled.
    Segment *s_mmr_m2 = mmr_measure->ensure_segment_r(SegmentType::CHORD_REST, m1->ticks());
    StaffText *t_mmr_m2 = Factory::create_staff_text(s_mmr_m2);
    t_mmr_m2->set_track(0);
    t_mmr_m2->link_to(t_second);
    EXPECT_EQ(t_second->main_linked_element(), t_mmr_m2);
    master.style().set(Sid::CREATE_MULTI_MEASURE_RESTS, false);
    EXPECT_EQ(t_second->main_linked_element(), t_second);
    t_mmr_m2->unlink();

    delete t_first;
    delete t_second;
    delete t_mmr;
    delete t_mmr_m2;
    m1->mutldata()->mm_rest = nullptr;
    delete mmr_measure;
    EXPECT_EQ(pool->live_group_count(), baseline_groups);

    // Leaving scope destroys Document / MasterScore, exercising ~LinkGroupPool() live_group_count_ == 0 assertion.
}
