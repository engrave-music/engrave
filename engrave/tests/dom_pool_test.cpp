/* SPDX-License-Identifier: GPL-3.0-only */

#include <array>
#include <cstdint>
#include <stdexcept>

#include <loia/hash_map.h>
#include <loia/vec.h>

#include "engraving/dom/accidental.h"
#include "engraving/dom/ambitus.h"
#include "engraving/dom/arpeggio.h"
#include "engraving/dom/articulation.h"
#include "engraving/dom/barline.h"
#include "engraving/dom/beam.h"
#include "engraving/dom/box.h"
#include "engraving/dom/chord.h"
#include "engraving/dom/chordline.h"
#include "engraving/dom/deadslapped.h"
#include "engraving/dom/domid.h"
#include "engraving/dom/dummyparent.h"
#include "engraving/dom/dynamic.h"
#include "engraving/dom/excerpt.h"
#include "engraving/dom/factory.h"
#include "engraving/dom/figuredbass.h"
#include "engraving/dom/fingering.h"
#include "engraving/dom/fret.h"
#include "engraving/dom/glissando.h"
#include "engraving/dom/hairpin.h"
#include "engraving/dom/harmony.h"
#include "engraving/dom/harppedaldiagram.h"
#include "engraving/dom/jump.h"
#include "engraving/dom/layoutbreak.h"
#include "engraving/dom/lyrics.h"
#include "engraving/dom/marker.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/measurenumber.h"
#include "engraving/dom/mmrest.h"
#include "engraving/dom/mmrestrange.h"
#include "engraving/dom/note.h"
#include "engraving/dom/ornament.h"
#include "engraving/dom/page.h"
#include "engraving/dom/parenthesis.h"
#include "engraving/dom/part.h"
#include "engraving/dom/rangelock.h"
#include "engraving/dom/rest.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/sharedpart.h"
#include "engraving/dom/slur.h"
#include "engraving/dom/soundflag.h"
#include "engraving/dom/spacer.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/stafftext.h"
#include "engraving/dom/stringtunings.h"
#include "engraving/dom/symbol.h"
#include "engraving/dom/system.h"
#include "engraving/dom/text.h"
#include "engraving/dom/tie.h"
#include "engraving/dom/timesig.h"
#include "engraving/dom/tremolosinglechord.h"
#include "engraving/dom/tremolotwochord.h"
#include "engraving/dom/trill.h"
#include "engraving/dom/tuplet.h"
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
    bool dying_visible_in_dtor = false;
    bool dying_in_for_each_live = true;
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
        state->dying_visible_in_dtor = (state->pool->get(state->dying_id) == this);
        state->dying_in_for_each_live = false;
        state->pool->for_each_live([&](DomId live_id, ReentrantPoolItem &) {
            if (live_id == state->dying_id) state->dying_in_for_each_live = true;
        });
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
        DomId failed_pre_id{};
        EXPECT_THROW(pool.emplace_with([&](void *mem, DomId pre_id) {
            failed_pre_id = pre_id;
            return loia::construct_at(reinterpret_cast<ThrowingPoolItem *>(mem), 1u, true);
        }),
                     std::runtime_error);
        EXPECT_TRUE(pool.empty());
        EXPECT_EQ(pool.get(failed_pre_id), nullptr);
        const auto [id0, ptr0] = pool.emplace(10u, false);
        EXPECT_EQ(id0.index(), 0u);
        EXPECT_EQ(id0.generation(), 2u);
        EXPECT_EQ(pool.get(failed_pre_id), nullptr);
        EXPECT_EQ(ptr0->value, 10u);
        pool.destroy(ptr0, id0.index());
        EXPECT_THROW(pool.emplace(2u, true), std::runtime_error);
        EXPECT_TRUE(pool.empty());
        const auto [id1, ptr1] = pool.emplace(20u, false);
        EXPECT_EQ(id1.index(), 0u);
        EXPECT_EQ(id1.generation(), 4u);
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

        EXPECT_TRUE(state.dying_visible_in_dtor);
        EXPECT_FALSE(state.dying_in_for_each_live);
        EXPECT_FALSE(state.released_in_dtor);
        EXPECT_EQ(pool.get(id), nullptr);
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

TEST(DomPool, LayoutPoolBitSeparationAndScoreResolveCrossPool) {
    const DomId authored_slot1 = DomId::make(1u, 1u, ElementType::NOTE, false);
    const DomId layout_slot1 = DomId::make(1u, 1u, ElementType::NOTE, true);
    EXPECT_FALSE(authored_slot1.is_null());
    EXPECT_FALSE(layout_slot1.is_null());
    EXPECT_FALSE(authored_slot1.is_layout_pool());
    EXPECT_TRUE(layout_slot1.is_layout_pool());
    EXPECT_EQ(authored_slot1.index(), 0u);
    EXPECT_EQ(layout_slot1.index(), 0u);
    EXPECT_NE(authored_slot1, layout_slot1);
    EXPECT_NE(authored_slot1.slot, layout_slot1.slot);

    constexpr std::string_view xml = R"(<?xml version="1.0" encoding="UTF-8"?>
<museScore version="4.70"><Score><Division>480</Division>
<Part id="1"><Staff id="1"/><Instrument id="piano"><trackName>Piano</trackName></Instrument></Part>
<Staff id="1">
  <Measure><voice>
    <TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
    <Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
    <Chord><durationType>quarter</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>
    <Rest><durationType>half</durationType></Rest>
  </voice></Measure>
</Staff></Score></museScore>)";

    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);
    auto *lds = master.layout_data_store();
    ASSERT_NE(lds, nullptr);

    Segment *seg = master.first_measure()->first(SegmentType::CHORD_REST);
    ASSERT_NE(seg, nullptr);
    Chord *authored_chord = to_chord(seg->element(0));
    ASSERT_NE(authored_chord, nullptr);
    Note *authored_note = authored_chord->up_note();
    ASSERT_NE(authored_note, nullptr);

    // First Note in AuthoredPool and first Note in LayoutPool both occupy slot index 0,
    // separated solely by DomId::layout_pool_bit.
    OwnedPtr<Note> layout_note(authored_note->clone_layout());
    ASSERT_NE(layout_note.get(), nullptr);
    EXPECT_FALSE(authored_note->dom_id().is_layout_pool());
    EXPECT_TRUE(layout_note->dom_id().is_layout_pool());
    EXPECT_EQ(authored_note->dom_id().index(), 0u);
    EXPECT_EQ(layout_note->dom_id().index(), 0u);
    EXPECT_NE(authored_note->dom_id(), layout_note->dom_id());

    const NoteId authored_id = EngravingObject::dom_handle(authored_note);
    const NoteId layout_id = EngravingObject::dom_handle(layout_note.get());
    EXPECT_EQ(master.resolve(authored_id), authored_note);
    EXPECT_EQ(master.resolve(layout_id), layout_note.get());
    EXPECT_EQ(master.dom_pool()->get(layout_id), nullptr);
    EXPECT_EQ(lds->dom_pool().get(authored_id), nullptr);
    EXPECT_EQ(master.resolve(ItemId{authored_id}), authored_note);
    EXPECT_EQ(master.resolve(ItemId{layout_id}), layout_note.get());

    // A LayoutPool spanner can reference BOTH an AuthoredPool endpoint and a LayoutPool endpoint
    // on the same Score without slot aliasing.
    OwnedPtr<Slur> layout_slur([&] {
        ScopedLayoutAllocation layout_alloc(&master);
        return Factory::create_slur(master.dummy());
    }());
    ASSERT_TRUE(layout_slur->dom_id().is_layout_pool());
    layout_slur->set_start_element(authored_note);
    layout_slur->set_end_element(layout_note.get());
    EXPECT_EQ(layout_slur->start_element(), authored_note);
    EXPECT_EQ(layout_slur->end_element(), layout_note.get());

    layout_note.reset();
    EXPECT_EQ(master.resolve(layout_id), nullptr);
    EXPECT_EQ(layout_slur->end_element(), nullptr);
    EXPECT_EQ(layout_slur->start_element(), authored_note);
}

TEST(DomPool, TiesAndSpannersGenerationalSafetyOnDestroyedEndpoints) {
    constexpr std::string_view xml = R"(<?xml version="1.0" encoding="UTF-8"?>
<museScore version="4.70"><Score><Division>480</Division>
<Part id="1"><Staff id="1"/><Instrument id="piano"><trackName>Piano</trackName></Instrument></Part>
<Staff id="1">
  <Measure><voice>
    <TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
    <Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
    <Chord><durationType>quarter</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>
    <Rest><durationType>half</durationType></Rest>
  </voice></Measure>
</Staff></Score></museScore>)";

    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);

    Segment *seg1 = master.first_measure()->first(SegmentType::CHORD_REST);
    Segment *seg2 = seg1->next(SegmentType::CHORD_REST);
    ASSERT_TRUE(seg1 && seg2);
    Chord *c1 = to_chord(seg1->element(0));
    Chord *c2 = to_chord(seg2->element(0));
    ASSERT_TRUE(c1 && c2);
    Note *n1 = c1->up_note();
    Note *n2 = c2->up_note();
    ASSERT_TRUE(n1 && n2);

    // 1. Spanner::start_element() / end_element() return nullptr once the endpoint is destroyed,
    // even if a new object later recycles the exact pool slot with generation + 1.
    Note *ephemeral_start = n1->clone();
    ephemeral_start->set_ownership_parent(master.dummy());
    Note *ephemeral_end = n2->clone();
    ephemeral_end->set_ownership_parent(master.dummy());
    const DomId old_start_id = ephemeral_start->dom_id();

    OwnedPtr<Slur> slur(Factory::create_slur(master.dummy()));
    slur->set_start_element(ephemeral_start);
    slur->set_end_element(ephemeral_end);
    ASSERT_EQ(slur->start_element(), ephemeral_start);
    ASSERT_EQ(slur->end_element(), ephemeral_end);

    delete ephemeral_start;
    EXPECT_EQ(slur->start_element(), nullptr);
    EXPECT_EQ(slur->end_element(), ephemeral_end);

    // Reuse the freed Note slot -> stale ItemId must still resolve to nullptr.
    OwnedPtr<Note> recycled_note(n1->clone());
    recycled_note->set_ownership_parent(master.dummy());
    EXPECT_EQ(recycled_note->dom_id().index(), old_start_id.index());
    EXPECT_EQ(recycled_note->dom_id().generation(), old_start_id.generation() + 1u);
    EXPECT_EQ(slur->start_element(), nullptr);

    delete ephemeral_end;
    EXPECT_EQ(slur->end_element(), nullptr);

    // 2. Note::tie_for() / tie_back() / spanner_for() / spanner_back() and TieJumpPoint::note()
    // reject destroyed targets cleanly without dangling pointers.
    Tie *tie = Factory::create_tie(master.dummy());
    tie->set_start_element(n1);
    tie->set_end_element(n2);
    n1->set_tie_for(tie);
    n2->set_tie_back(tie);
    ASSERT_EQ(n1->tie_for(), tie);
    ASSERT_EQ(n2->tie_back(), tie);

    delete tie;
    EXPECT_EQ(n1->tie_for(), nullptr);
    EXPECT_EQ(n2->tie_back(), nullptr);
    EXPECT_EQ(n1->tie_for_non_partial(), nullptr);
    EXPECT_EQ(n2->tie_back_non_partial(), nullptr);

    Glissando *gliss = Factory::create_glissando(master.dummy());
    gliss->set_start_element(n1);
    gliss->set_end_element(n2);
    n1->add_spanner_for(gliss);
    n2->add_spanner_back(gliss);
    ASSERT_EQ(n1->spanner_for().size(), 1u);
    ASSERT_EQ(n2->spanner_back().size(), 1u);

    delete gliss;
    EXPECT_TRUE(n1->spanner_for().empty());
    EXPECT_TRUE(n2->spanner_back().empty());

    // 3. Chord::starting_spanners() / ending_spanners() and TieJumpPoint::note() reject destroyed targets.
    Slur *ephemeral_slur = Factory::create_slur(master.dummy());
    c1->add_starting_spanner(ephemeral_slur);
    c2->add_ending_spanner(ephemeral_slur);
    ASSERT_EQ(c1->starting_spanners().size(), 1u);
    ASSERT_EQ(c2->ending_spanners().size(), 1u);
    delete ephemeral_slur;
    EXPECT_TRUE(c1->starting_spanners().empty());
    EXPECT_TRUE(c2->ending_spanners().empty());

    Note *jp_target = n2->clone();
    jp_target->set_ownership_parent(master.dummy());
    auto *jp = new TieJumpPoint(jp_target, false, 0, true);
    n1->tie_jump_points()->add(jp);
    ASSERT_EQ(jp->note(), jp_target);
    delete jp_target;
    EXPECT_EQ(jp->note(), nullptr);
    EXPECT_EQ(jp->end_tie(), nullptr);
    n1->tie_jump_points()->clear();
}

TEST(DomPool, TupletsBeamsAndChordRefsGenerationalSafetyOnDestroyedEndpoints) {
    constexpr std::string_view xml = R"(<?xml version="1.0" encoding="UTF-8"?>
<museScore version="4.70"><Score><Division>480</Division>
<Part id="1"><Staff id="1"/><Instrument id="piano"><trackName>Piano</trackName></Instrument></Part>
<Staff id="1">
  <Measure><voice>
    <TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
    <Chord><durationType>eighth</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
    <Chord><durationType>eighth</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>
    <Rest><durationType>half</durationType></Rest>
    <Rest><durationType>quarter</durationType></Rest>
  </voice></Measure>
</Staff></Score></museScore>)";

    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);

    Measure *m1 = master.first_measure();
    ASSERT_NE(m1, nullptr);
    Segment *seg1 = m1->first(SegmentType::CHORD_REST);
    Segment *seg2 = seg1 ? seg1->next(SegmentType::CHORD_REST) : nullptr;
    ASSERT_TRUE(seg1 && seg2);
    Chord *c1 = to_chord(seg1->element(0));
    Chord *c2 = to_chord(seg2->element(0));
    ASSERT_TRUE(c1 && c2);
    Note *n1 = c1->up_note();
    Note *n2 = c2->up_note();
    ASSERT_TRUE(n1 && n2);

    // 1. DurationElement::tuplet() & Tuplet::elements() across AuthoredPool and LayoutPool,
    // including destroyed elements and nested tuplets.
    {
        Chord *tc1 = c1->clone();
        tc1->set_ownership_parent(master.dummy());
        Chord *tc2 = c2->clone();
        tc2->set_ownership_parent(master.dummy());

        OwnedPtr<Tuplet> outer(Factory::create_tuplet(master.dummy()));
        Tuplet *inner = Factory::create_tuplet(master.dummy());
        inner->add(tc1);
        inner->add(tc2);
        outer->add(inner);
        ASSERT_EQ(tc1->tuplet(), inner);
        ASSERT_EQ(inner->tuplet(), outer.get());
        ASSERT_EQ(tc1->top_tuplet(), outer.get());
        ASSERT_EQ(inner->elements().size(), 2u);
        ASSERT_EQ(outer->elements().size(), 1u);

        // Destroying tc1 without calling inner->remove(tc1) leaves a stale handle in current_elements_
        // that resolves out cleanly without dangling.
        const DomId old_tc1_id = tc1->dom_id();
        delete tc1;
        ASSERT_EQ(inner->elements().size(), 1u);
        EXPECT_EQ(inner->elements().front(), tc2);

        // Recycling the freed Chord slot does not resurrect the stale tuplet entry.
        OwnedPtr<Chord> recycled_chord(c1->clone());
        recycled_chord->set_ownership_parent(master.dummy());
        EXPECT_EQ(recycled_chord->dom_id().index(), old_tc1_id.index());
        EXPECT_EQ(recycled_chord->dom_id().generation(), old_tc1_id.generation() + 1u);
        ASSERT_EQ(inner->elements().size(), 1u);
        EXPECT_EQ(inner->elements().front(), tc2);

        // Destroying inner clears tc2->tuplet() and drops inner from outer->elements().
        delete inner;
        EXPECT_EQ(tc2->tuplet(), nullptr);
        EXPECT_TRUE(outer->elements().empty());

        // LayoutPool tuplet can reference an AuthoredPool DurationElement via DomId::layout_pool_bit.
        OwnedPtr<Tuplet> layout_tuplet([&] {
            ScopedLayoutAllocation layout_alloc(&master);
            return Factory::create_tuplet(master.dummy());
        }());
        ASSERT_TRUE(layout_tuplet->dom_id().is_layout_pool());
        layout_tuplet->add(tc2);
        EXPECT_EQ(tc2->tuplet(), layout_tuplet.get());
        ASSERT_EQ(layout_tuplet->elements().size(), 1u);
        EXPECT_EQ(layout_tuplet->elements().front(), tc2);

        layout_tuplet.reset();
        EXPECT_EQ(tc2->tuplet(), nullptr);
        delete tc2;
    }

    // 2. ChordRest::beam() / authored_beam() & Beam::elements() across LayoutPool and AuthoredPool.
    {
        Chord *bc1 = c1->clone();
        bc1->set_ownership_parent(master.dummy());
        OwnedPtr<Chord> layout_bc2(c2->clone_layout());
        layout_bc2->set_ownership_parent(master.dummy());

        Beam *layout_beam = [&] {
            ScopedLayoutAllocation layout_alloc(&master);
            return Factory::create_beam(&master);
        }();
        ASSERT_TRUE(layout_beam->dom_id().is_layout_pool());
        layout_beam->add(bc1);
        layout_beam->add(layout_bc2.get());
        ASSERT_EQ(bc1->authored_beam(), layout_beam);
        ASSERT_EQ(layout_bc2->authored_beam(), layout_beam);
        ASSERT_EQ(layout_beam->elements().size(), 2u);
        EXPECT_EQ(layout_beam->elements()[0], bc1);
        EXPECT_EQ(layout_beam->elements()[1], layout_bc2.get());

        // Destroying a member removes/invalidates it cleanly from the beam.
        delete bc1;
        ASSERT_EQ(layout_beam->elements().size(), 1u);
        EXPECT_EQ(layout_beam->elements().front(), layout_bc2.get());

        // Destroying the beam clears the surviving chord's beam handle.
        delete layout_beam;
        EXPECT_EQ(layout_bc2->authored_beam(), nullptr);
        EXPECT_EQ(layout_bc2->beam(), nullptr);
    }

    // 3. Chord::span_arpeggio() resolves to nullptr after the borrowed Arpeggio is destroyed (even after slot reuse).
    {
        Arpeggio *arp = Factory::create_arpeggio(master.dummy());
        const DomId old_arp_id = arp->dom_id();
        c1->set_span_arpeggio(arp);
        ASSERT_EQ(c1->span_arpeggio(), arp);
        delete arp;
        EXPECT_EQ(c1->span_arpeggio(), nullptr);

        OwnedPtr<Arpeggio> recycled_arp(Factory::create_arpeggio(master.dummy()));
        EXPECT_EQ(recycled_arp->dom_id().index(), old_arp_id.index());
        EXPECT_EQ(recycled_arp->dom_id().generation(), old_arp_id.generation() + 1u);
        EXPECT_EQ(c1->span_arpeggio(), nullptr);
    }

    // 4. Chord::tremolo_two_chord() & TremoloTwoChord::chord1() / chord2() ownership and generational safety.
    {
        Chord *tc1 = c1->clone();
        tc1->set_ownership_parent(master.dummy());
        Chord *tc2 = c2->clone();
        tc2->set_ownership_parent(master.dummy());

        TremoloTwoChord *trem = Factory::create_tremolo_two_chord(tc1);
        const TremoloTwoChordId trem_id{trem->dom_id()};
        trem->set_chords(tc1, tc2);
        tc1->set_tremolo_two_chord(trem, false);
        tc2->set_tremolo_two_chord(trem, false);
        ASSERT_EQ(trem->chord1(), tc1);
        ASSERT_EQ(trem->chord2(), tc2);
        ASSERT_EQ(tc1->tremolo_two_chord(), trem);
        ASSERT_EQ(tc2->tremolo_two_chord(), trem);

        // Destroying chord2 clears chord2_ without destroying the chord1-owned TremoloTwoChord.
        delete tc2;
        EXPECT_EQ(trem->chord2(), nullptr);
        EXPECT_EQ(master.resolve(trem_id), trem);
        EXPECT_EQ(tc1->tremolo_two_chord(), trem);

        // Destroying chord1 deletes the owned TremoloTwoChord cleanly.
        delete tc1;
        EXPECT_EQ(master.resolve(trem_id), nullptr);

        // Destroying a standalone TremoloTwoChord clears both chords' handles.
        OwnedPtr<Chord> tc3(c1->clone());
        tc3->set_ownership_parent(master.dummy());
        OwnedPtr<Chord> tc4(c2->clone());
        tc4->set_ownership_parent(master.dummy());
        TremoloTwoChord *standalone = Factory::create_tremolo_two_chord(tc3.get());
        standalone->set_chords(tc3.get(), tc4.get());
        tc3->set_tremolo_two_chord(standalone, false);
        tc4->set_tremolo_two_chord(standalone, false);
        ASSERT_EQ(tc3->tremolo_two_chord(), standalone);
        ASSERT_EQ(tc4->tremolo_two_chord(), standalone);
        delete standalone;
        EXPECT_EQ(tc3->tremolo_two_chord(), nullptr);
        EXPECT_EQ(tc4->tremolo_two_chord(), nullptr);
    }

    // 5. ChordLine::note() resolves to nullptr after the referenced Note is destroyed and its slot is recycled.
    {
        Note *ephemeral_note = n1->clone();
        ephemeral_note->set_ownership_parent(master.dummy());
        const DomId old_note_id = ephemeral_note->dom_id();

        OwnedPtr<ChordLine> cl(Factory::create_chord_line(master.dummy()));
        cl->set_chord_line_type(ChordLineType::FALL);
        cl->set_note(ephemeral_note);
        ASSERT_EQ(cl->note(), ephemeral_note);

        delete ephemeral_note;
        EXPECT_EQ(cl->note(), nullptr);

        OwnedPtr<Note> recycled(n1->clone());
        recycled->set_ownership_parent(master.dummy());
        EXPECT_EQ(recycled->dom_id().index(), old_note_id.index());
        EXPECT_EQ(recycled->dom_id().generation(), old_note_id.generation() + 1u);
        EXPECT_EQ(cl->note(), nullptr);
    }

    // 6. NoteParenthesisInfo::notes() skips destroyed notes without dangling.
    {
        Note *pn1 = n1->clone();
        pn1->set_ownership_parent(master.dummy());
        Note *pn2 = n2->clone();
        pn2->set_ownership_parent(master.dummy());

        NoteParenthesisInfo info(loia::Vec<Note *>::of(pn1, pn2));
        ASSERT_EQ(info.notes().size(), 2u);
        EXPECT_TRUE(info.contains(pn1));
        EXPECT_TRUE(info.contains(pn2));

        const DomId old_pn1_id = pn1->dom_id();
        delete pn1;
        ASSERT_EQ(info.notes().size(), 1u);
        EXPECT_EQ(info.notes().front(), pn2);

        OwnedPtr<Note> recycled(n1->clone());
        recycled->set_ownership_parent(master.dummy());
        EXPECT_EQ(recycled->dom_id().index(), old_pn1_id.index());
        EXPECT_EQ(recycled->dom_id().generation(), old_pn1_id.generation() + 1u);
        ASSERT_EQ(info.notes().size(), 1u);
        EXPECT_EQ(info.notes().front(), pn2);

        delete pn2;
        EXPECT_TRUE(info.notes().empty());
    }
}

TEST(DomPool, RemainingSemanticCrossRefsGenerationalSafetyOnDestroyedTargets) {
    constexpr std::string_view xml = R"(<?xml version="1.0" encoding="UTF-8"?>
<museScore version="4.70"><Score><Division>480</Division>
<Part id="1"><Staff id="1"/><Instrument id="piano"><trackName>Piano</trackName></Instrument></Part>
<Staff id="1">
  <Measure><voice>
    <TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
    <Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
    <Chord><durationType>quarter</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>
    <Rest><durationType>half</durationType></Rest>
  </voice></Measure>
  <Measure><voice>
    <Chord><durationType>whole</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>
  </voice></Measure>
</Staff></Score></museScore>)";

    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);

    Measure *m1 = master.first_measure();
    Measure *m2 = m1 ? m1->next_measure() : nullptr;
    ASSERT_TRUE(m1 && m2);
    Segment *seg1 = m1->first(SegmentType::CHORD_REST);
    Segment *seg2 = seg1 ? seg1->next(SegmentType::CHORD_REST) : nullptr;
    ASSERT_TRUE(seg1 && seg2);
    Chord *c1 = to_chord(seg1->element(0));
    Chord *c2 = to_chord(seg2->element(0));
    ASSERT_TRUE(c1 && c2);
    Part *part = master.parts().front();
    Staff *staff = master.staff(0);
    ASSERT_TRUE(part && staff);

    // 1. LyricsLine::next_lyrics() rejects destroyed Lyrics even after slot reuse.
    {
        Lyrics *ephemeral_lyrics = Factory::create_lyrics(master.dummy());
        const DomId old_id = ephemeral_lyrics->dom_id();

        OwnedPtr<LyricsLine> line(Factory::create_lyrics_line(master.dummy()));
        line->set_next_lyrics(ephemeral_lyrics);
        ASSERT_EQ(line->next_lyrics(), ephemeral_lyrics);

        delete ephemeral_lyrics;
        EXPECT_EQ(line->next_lyrics(), nullptr);

        OwnedPtr<Lyrics> recycled(Factory::create_lyrics(master.dummy()));
        EXPECT_EQ(recycled->dom_id().index(), old_id.index());
        EXPECT_EQ(recycled->dom_id().generation(), old_id.generation() + 1u);
        EXPECT_EQ(line->next_lyrics(), nullptr);
    }

    // 2. Dynamic::{left_hairpin,right_hairpin} live in Dynamic::LayoutData as HairpinId:
    // cleared on LayoutDataStore::clear() and safe when Hairpin is destroyed.
    {
        OwnedPtr<Dynamic> dyn(Factory::create_dynamic(seg2));
        dyn->set_track(0);

        Hairpin *left_hp = Factory::create_hairpin(master.dummy());
        left_hp->set_track(0);
        left_hp->set_tick(seg1->tick());
        left_hp->set_tick2(seg2->tick());
        master.add_spanner(left_hp);

        Hairpin *right_hp = Factory::create_hairpin(master.dummy());
        right_hp->set_track(0);
        right_hp->set_tick(seg2->tick());
        right_hp->set_tick2(m2->tick());
        master.add_spanner(right_hp);

        dyn->find_adjacent_hairpins();
        ASSERT_EQ(dyn->left_hairpin(), left_hp);
        ASSERT_EQ(dyn->right_hairpin(), right_hp);
        EXPECT_FALSE(dyn->has_left_grip());
        EXPECT_FALSE(dyn->has_right_grip());

        const DomId old_left_id = left_hp->dom_id();
        master.remove_spanner(left_hp);
        delete left_hp;
        EXPECT_EQ(dyn->left_hairpin(), nullptr);
        EXPECT_TRUE(dyn->has_left_grip());
        EXPECT_EQ(dyn->right_hairpin(), right_hp);

        OwnedPtr<Hairpin> recycled_hp(Factory::create_hairpin(master.dummy()));
        EXPECT_EQ(recycled_hp->dom_id().index(), old_left_id.index());
        EXPECT_EQ(recycled_hp->dom_id().generation(), old_left_id.generation() + 1u);
        EXPECT_EQ(dyn->left_hairpin(), nullptr);

        master.layout_data_store()->clear();
        EXPECT_EQ(dyn->right_hairpin(), nullptr);

        master.remove_spanner(right_hp);
        delete right_hp;
    }

    // 3. Part::{harp_diagrams,string_tunings,shared_part} & SharedPart::origin_parts().
    {
        HarpPedalDiagram *harp = Factory::create_harp_pedal_diagram(seg1);
        const DomId old_harp_id = harp->dom_id();
        part->add_harp_diagram(harp);
        ASSERT_EQ(part->current_harp_diagram(seg1->tick()), harp);
        ASSERT_EQ(part->harp_diagrams().size(), 1u);

        delete harp;
        EXPECT_EQ(part->current_harp_diagram(seg1->tick()), nullptr);
        EXPECT_TRUE(part->harp_diagrams().empty());

        OwnedPtr<HarpPedalDiagram> recycled_harp(Factory::create_harp_pedal_diagram(seg1));
        EXPECT_EQ(recycled_harp->dom_id().index(), old_harp_id.index());
        EXPECT_EQ(recycled_harp->dom_id().generation(), old_harp_id.generation() + 1u);
        EXPECT_EQ(part->current_harp_diagram(seg1->tick()), nullptr);
        part->clear_harp_diagrams();

        StringTunings *tunings = Factory::create_string_tunings(seg2);
        const DomId old_tunings_id = tunings->dom_id();
        part->add_string_tunings(tunings);
        ASSERT_EQ(part->next_string_tuning(seg1->tick()), tunings);
        ASSERT_EQ(part->string_tunings().size(), 1u);

        delete tunings;
        EXPECT_EQ(part->next_string_tuning(seg1->tick()), nullptr);
        EXPECT_TRUE(part->string_tunings().empty());

        OwnedPtr<StringTunings> recycled_tunings(Factory::create_string_tunings(seg2));
        EXPECT_EQ(recycled_tunings->dom_id().index(), old_tunings_id.index());
        EXPECT_EQ(recycled_tunings->dom_id().generation(), old_tunings_id.generation() + 1u);
        EXPECT_EQ(part->next_string_tuning(seg1->tick()), nullptr);

        Part *ephemeral_origin = Factory::create_part(&master);
        const DomId old_origin_id = ephemeral_origin->dom_id();
        SharedPart *shared = Factory::create_shared_part(&master);
        const DomId old_shared_id = shared->dom_id();
        shared->add_origin_part(ephemeral_origin);
        ASSERT_EQ(ephemeral_origin->shared_part(), shared);
        ASSERT_EQ(shared->origin_parts().size(), 1u);
        EXPECT_EQ(shared->origin_parts().front(), ephemeral_origin);

        delete ephemeral_origin;
        EXPECT_TRUE(shared->origin_parts().empty());

        OwnedPtr<Part> recycled_origin(Factory::create_part(&master));
        EXPECT_EQ(recycled_origin->dom_id().index(), old_origin_id.index());
        EXPECT_EQ(recycled_origin->dom_id().generation(), old_origin_id.generation() + 1u);
        EXPECT_TRUE(shared->origin_parts().empty());

        part->set_shared_part(shared);
        ASSERT_EQ(part->shared_part(), shared);
        delete shared;
        EXPECT_EQ(part->shared_part(), nullptr);

        OwnedPtr<SharedPart> recycled_shared(Factory::create_shared_part(&master));
        EXPECT_EQ(recycled_shared->dom_id().index(), old_shared_id.index());
        EXPECT_EQ(recycled_shared->dom_id().generation(), old_shared_id.generation() + 1u);
        EXPECT_EQ(part->shared_part(), nullptr);
        part->set_shared_part(nullptr);
    }

    // 4. Staff::timesigs_ rejects destroyed TimeSig even after slot reuse.
    {
        Segment *ts_seg = m1->first(SegmentType::TIME_SIG);
        ASSERT_NE(ts_seg, nullptr);
        TimeSig *orig_ts = staff->time_sig(Fraction(0, 1));
        ASSERT_NE(orig_ts, nullptr);

        TimeSig *ephemeral_ts = Factory::create_time_sig(ts_seg);
        const DomId old_ts_id = ephemeral_ts->dom_id();
        staff->add_time_sig(ephemeral_ts);
        ASSERT_EQ(staff->time_sig(Fraction(0, 1)), ephemeral_ts);

        delete ephemeral_ts;
        EXPECT_EQ(staff->time_sig(Fraction(0, 1)), nullptr);
        EXPECT_EQ(staff->next_time_sig(Fraction(0, 1)), nullptr);

        OwnedPtr<TimeSig> recycled_ts(Factory::create_time_sig(ts_seg));
        EXPECT_EQ(recycled_ts->dom_id().index(), old_ts_id.index());
        EXPECT_EQ(recycled_ts->dom_id().generation(), old_ts_id.generation() + 1u);
        EXPECT_EQ(staff->time_sig(Fraction(0, 1)), nullptr);

        // Restore original TimeSig entry.
        staff->add_time_sig(orig_ts);
        EXPECT_EQ(staff->time_sig(Fraction(0, 1)), orig_ts);
    }

    // 5. Score::system_object_staves_ skips destroyed Staff even after slot reuse.
    {
        Staff *ephemeral_staff = Factory::create_staff(part);
        const DomId old_staff_id = ephemeral_staff->dom_id();
        master.add_system_object_staff(ephemeral_staff);
        ASSERT_EQ(master.system_object_staves().size(), 1u);
        EXPECT_EQ(master.system_object_staves().front(), ephemeral_staff);

        delete ephemeral_staff;
        EXPECT_TRUE(master.system_object_staves().empty());

        OwnedPtr<Staff> recycled_staff(Factory::create_staff(part));
        EXPECT_EQ(recycled_staff->dom_id().index(), old_staff_id.index());
        EXPECT_EQ(recycled_staff->dom_id().generation(), old_staff_id.generation() + 1u);
        EXPECT_TRUE(master.system_object_staves().empty());
        master.clear_system_object_staves();
    }

    // 6. RangeLock::{start_mb,end_mb} & RangeLocks reject destroyed MeasureBase endpoints.
    {
        Measure *ephemeral_m = Factory::create_measure(&master);
        ephemeral_m->set_tick(m2->end_tick());
        const DomId old_m_id = ephemeral_m->dom_id();

        RangeLock lock(m2, ephemeral_m);
        ASSERT_EQ(lock.start_mb(), m2);
        ASSERT_EQ(lock.end_mb(), ephemeral_m);
        master.add_system_lock(lock);
        ASSERT_EQ(master.system_locks()->all_locks().size(), 1u);
        ASSERT_NE(master.system_locks()->lock_starting_at(m2), nullptr);

        delete ephemeral_m;
        EXPECT_EQ(lock.end_mb(), nullptr);
        EXPECT_EQ(lock.start_mb(), m2);
        EXPECT_FALSE(lock.contains(m2));
        EXPECT_TRUE(master.system_locks()->all_locks().empty());
        EXPECT_EQ(master.system_locks()->lock_starting_at(m2), nullptr);
        EXPECT_EQ(master.system_locks()->lock_containing(m2), nullptr);

        OwnedPtr<Measure> recycled_m(Factory::create_measure(&master));
        EXPECT_EQ(recycled_m->dom_id().index(), old_m_id.index());
        EXPECT_EQ(recycled_m->dom_id().generation(), old_m_id.generation() + 1u);
        EXPECT_EQ(lock.end_mb(), nullptr);
        master.clear_system_locks();
    }

    // 7. Excerpt::parts_ skips destroyed Part even after slot reuse.
    {
        Part *ephemeral_part = Factory::create_part(&master);
        const DomId old_part_id = ephemeral_part->dom_id();

        Excerpt excerpt(&master);
        excerpt.set_parts(loia::Vec<Part *>::of(part, ephemeral_part));
        ASSERT_EQ(excerpt.parts().size(), 2u);
        EXPECT_TRUE(excerpt.contains_part(ephemeral_part));

        delete ephemeral_part;
        ASSERT_EQ(excerpt.parts().size(), 1u);
        EXPECT_EQ(excerpt.parts().front(), part);

        OwnedPtr<Part> recycled_part(Factory::create_part(&master));
        EXPECT_EQ(recycled_part->dom_id().index(), old_part_id.index());
        EXPECT_EQ(recycled_part->dom_id().generation(), old_part_id.generation() + 1u);
        ASSERT_EQ(excerpt.parts().size(), 1u);
        EXPECT_EQ(excerpt.parts().front(), part);
        EXPECT_FALSE(excerpt.contains_part(recycled_part.get()));
    }

    // 8. MasterScore::midi_mapping_::part_ resolves to nullptr after Part destruction.
    {
        Part *ephemeral_part = Factory::create_part(&master);
        const DomId old_part_id = ephemeral_part->dom_id();
        InstrChannel *ch = ephemeral_part->instrument()->channel(0);
        ASSERT_NE(ch, nullptr);
        const size_t before_count = master.midi_mapping().size();
        master.add_midi_mapping(ch, ephemeral_part, 0, 1);
        ASSERT_EQ(master.midi_mapping().size(), before_count + 1u);
        ASSERT_EQ(master.midi_mapping(static_cast<int>(before_count))->part(), ephemeral_part);

        delete ephemeral_part;
        EXPECT_EQ(master.midi_mapping(static_cast<int>(before_count))->part(), nullptr);

        OwnedPtr<Part> recycled_part(Factory::create_part(&master));
        EXPECT_EQ(recycled_part->dom_id().index(), old_part_id.index());
        EXPECT_EQ(recycled_part->dom_id().generation(), old_part_id.generation() + 1u);
        EXPECT_EQ(master.midi_mapping(static_cast<int>(before_count))->part(), nullptr);

        master.rebuild_midi_mapping();
        EXPECT_EQ(master.midi_mapping().size(), before_count);
    }
}

TEST(DomPool, BackboneOwnershipTreeDomHandlesScoreSlotsRangeAndMStaffTeardown) {
    static_assert(sizeof(EngravingObject) == 48);
    static_assert(sizeof(void *) != 8 || sizeof(EngravingItem) == 136);
    static_assert(sizeof(void *) != 8 || sizeof(Segment) == 360);
    static_assert(std::random_access_iterator<DomHandleRange<EngravingItem>::Iterator>);

    constexpr std::string_view xml = R"(<?xml version="1.0" encoding="UTF-8"?>
<museScore version="4.70"><Score><Division>480</Division>
<Part id="1"><Staff id="1"/><Instrument id="piano"><trackName>Piano</trackName></Instrument></Part>
<Staff id="1">
  <Measure><voice>
    <TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
    <StaffText><text>dolce</text></StaffText>
    <Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
    <Rest><durationType>half</durationType></Rest>
    <Rest><durationType>quarter</durationType></Rest>
  </voice></Measure>
</Staff></Score></museScore>)";

    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);
    DomPoolStore *authored = master.dom_pool();
    ASSERT_NE(authored, nullptr);

    // 1. Score DomId registration for MasterScore and Excerpt Score, plus generation bump on excerpt teardown.
    const ScoreId master_id = EngravingObject::dom_handle<Score>(&master);
    ASSERT_FALSE(master_id.is_null());
    EXPECT_EQ(master_id.type(), ElementType::SCORE);
    EXPECT_EQ(master.resolve(master_id), &master);
    EXPECT_EQ(master.resolve(MasterScoreId{master_id.id}), &master);
    EXPECT_EQ(master.resolve(ObjectId{master_id.id}), &master);
    EXPECT_EQ(master.resolve_object(master_id.id), &master);

    Score *excerpt1 = master.create_score();
    const ScoreId ex1_id = EngravingObject::dom_handle<Score>(excerpt1);
    ASSERT_FALSE(ex1_id.is_null());
    EXPECT_EQ(ex1_id.type(), ElementType::SCORE);
    EXPECT_NE(ex1_id, master_id);
    EXPECT_EQ(master.resolve(ex1_id), excerpt1);
    EXPECT_EQ(excerpt1->resolve(ex1_id), excerpt1);
    EXPECT_EQ(excerpt1->resolve(master_id), &master);
    EXPECT_EQ(excerpt1->resolve(MasterScoreId{ex1_id.id}), nullptr);
    EXPECT_EQ(excerpt1->dummy()->parent(), excerpt1);
    EXPECT_EQ(excerpt1->dummy()->ownership_parent(), excerpt1);

    delete excerpt1;
    EXPECT_EQ(master.resolve(ex1_id), nullptr);
    EXPECT_EQ(master.resolve_object(ex1_id.id), nullptr);

    Score *excerpt2 = master.create_score();
    const ScoreId ex2_id = EngravingObject::dom_handle<Score>(excerpt2);
    EXPECT_EQ(ex2_id.index(), ex1_id.index());
    EXPECT_EQ(ex2_id.generation(), ex1_id.generation() + 1u);
    EXPECT_EQ(master.resolve(ex2_id), excerpt2);
    EXPECT_EQ(master.resolve(ex1_id), nullptr);
    delete excerpt2;

    // 2. Uniform EngravingObject::ownership_parent() / parent() across Score, DummyParent, Part, Staff, Measure, Segment, Chord, Note.
    Part *part = master.parts().front();
    Staff *staff = master.staves().front();
    Measure *m1 = master.first_measure();
    Segment *cr_seg = m1->first(SegmentType::CHORD_REST);
    Chord *chord = to_chord(cr_seg->element(0));
    Note *note = chord->up_note();
    ASSERT_TRUE(part && staff && m1 && cr_seg && chord && note);

    EXPECT_EQ(master.parent(), nullptr);
    EXPECT_EQ(master.ownership_parent(), nullptr);
    EXPECT_EQ(master.dummy()->parent(), &master);
    EXPECT_EQ(master.dummy()->ownership_parent(), &master);
    EXPECT_EQ(part->ownership_parent(), &master);
    EXPECT_EQ(staff->ownership_parent(), part);
    EXPECT_EQ(m1->ownership_parent(), &master);
    EXPECT_EQ(cr_seg->ownership_parent(), m1);
    EXPECT_EQ(chord->ownership_parent(), cr_seg);
    EXPECT_EQ(note->ownership_parent(), chord);

    OwnedPtr<StaffText> parked(Factory::create_staff_text(master.dummy()));
    EXPECT_EQ(parked->parent(), master.dummy());
    EXPECT_EQ(parked->ownership_parent(), nullptr);
    EXPECT_TRUE(muse::contains(master.dummy()->owned(), static_cast<EngravingObject *>(parked.get())));
    parked.reset();

    // 3. DomHandleRange zero-copy view checks across backbone collections.
    const auto parts_range = master.parts();
    ASSERT_EQ(parts_range.size(), 1u);
    EXPECT_FALSE(parts_range.empty());
    EXPECT_EQ(parts_range[0], part);
    EXPECT_EQ(parts_range.front(), part);
    EXPECT_EQ(parts_range.back(), part);
    EXPECT_EQ(parts_range.handles().data(), master.part_ids().data());

    const auto part_staves_range = part->staves();
    ASSERT_EQ(part_staves_range.size(), 1u);
    EXPECT_EQ(part_staves_range.front(), staff);
    EXPECT_EQ(part_staves_range.handles().data(), part->staff_ids().data());

    const auto measures_range = master.measures()->items();
    ASSERT_EQ(measures_range.size(), 1u);
    EXPECT_EQ(measures_range[0], m1);
    EXPECT_EQ(measures_range.handles().data(), master.measures()->item_ids().data());

    const auto segs_range = m1->segments().items();
    ASSERT_FALSE(segs_range.empty());
    EXPECT_EQ(segs_range.handles().data(), m1->segments().item_ids().data());
    EXPECT_TRUE(muse::contains(segs_range, cr_seg));

    const auto elist_range = cr_seg->elist();
    ASSERT_EQ(elist_range.size(), 1u);
    EXPECT_EQ(elist_range.front(), chord);
    EXPECT_EQ(elist_range.handles().data(), cr_seg->elist_ids().data());

    const auto ann_range = cr_seg->annotations();
    ASSERT_EQ(ann_range.size(), 1u);
    EXPECT_TRUE(ann_range.front()->is_staff_text());
    EXPECT_EQ(ann_range.handles().data(), cr_seg->annotation_ids().data());

    // 4. TBox::text_ handle ownership & ctor/dtor teardown.
    const uint64_t live_before_tbox = authored->total_live();
    {
        OwnedPtr<TBox> tbox(Factory::create_t_box(&master));
        ASSERT_NE(tbox->text(), nullptr);
        EXPECT_EQ(tbox->text()->ownership_parent(), tbox.get());
        EXPECT_EQ(authored->total_live(), live_before_tbox + 2u);
    }
    EXPECT_EQ(authored->total_live(), live_before_tbox);

    // 5. MStaff value-move construction, move-assignment, and teardown via handles with zero pool leaks.
    const uint64_t live_before_mstaff = authored->total_live();
    {
        MeasureNumber *mn = Factory::create_measure_number(m1);
        MMRestRange *mmr = Factory::create_mm_rest_range(m1);
        Spacer *sp_up = Factory::create_spacer(m1);
        Spacer *sp_dn = Factory::create_spacer(m1);
        const MeasureNumberId mn_id = EngravingObject::dom_handle(mn);
        const MMRestRangeId mmr_id = EngravingObject::dom_handle(mmr);
        const SpacerId up_id = EngravingObject::dom_handle(sp_up);
        const SpacerId dn_id = EngravingObject::dom_handle(sp_dn);
        EXPECT_EQ(authored->total_live(), live_before_mstaff + 4u);

        MStaff ms1(&master);
        ms1.set_measure_number(mn);
        ms1.set_mm_range_text(mmr);
        ms1.set_vspacer_up(sp_up);
        ms1.set_vspacer_down(sp_dn);

        MStaff ms2(loia::move(ms1));
        EXPECT_EQ(ms1.measure_number(), nullptr);
        EXPECT_EQ(ms1.mm_range_text(), nullptr);
        EXPECT_EQ(ms1.vspacer_up(), nullptr);
        EXPECT_EQ(ms1.vspacer_down(), nullptr);
        EXPECT_EQ(ms2.measure_number(), mn);
        EXPECT_EQ(ms2.mm_range_text(), mmr);
        EXPECT_EQ(ms2.vspacer_up(), sp_up);
        EXPECT_EQ(ms2.vspacer_down(), sp_dn);

        MStaff ms3(&master);
        Spacer *replaced_up = Factory::create_spacer(m1);
        const SpacerId replaced_id = EngravingObject::dom_handle(replaced_up);
        ms3.set_vspacer_up(replaced_up);
        EXPECT_EQ(authored->total_live(), live_before_mstaff + 5u);

        ms3 = loia::move(ms2);
        EXPECT_EQ(master.resolve(replaced_id), nullptr);
        EXPECT_EQ(authored->total_live(), live_before_mstaff + 4u);
        EXPECT_EQ(ms3.measure_number(), mn);
        EXPECT_EQ(ms3.mm_range_text(), mmr);
        EXPECT_EQ(ms3.vspacer_up(), sp_up);
        EXPECT_EQ(ms3.vspacer_down(), sp_dn);

        // Destroying ms3 deletes all 4 handle-owned items.
        (void) mn_id;
        (void) mmr_id;
        (void) up_id;
        (void) dn_id;
    }
    EXPECT_EQ(authored->total_live(), live_before_mstaff);
}

TEST(DomPool, RhythmParenthesesAndLeafCompositeHandlesTeardownAndGenerations) {
    static_assert(sizeof(void *) != 8 || sizeof(EngravingItem) == 136);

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
    DomPoolStore *authored = master.dom_pool();
    ASSERT_NE(authored, nullptr);

    Measure *m1 = master.first_measure();
    Segment *cr_seg = m1->first(SegmentType::CHORD_REST);
    ASSERT_TRUE(m1 && cr_seg);

    // 1. Chord composite tree: notes, grace_notes, articulations, arpeggio, tremolo_single_chord,
    //    ChordRest::{lyrics, el}, Note::{accidental, el}, EngravingItem::{left, right}_parenthesis.
    const uint64_t live_before_chord = authored->total_live();
    NoteId note_id{};
    ChordId grace_id{};
    ArticulationId artic_id{};
    ArpeggioId arp_id{};
    TremoloSingleChordId tsc_id{};
    LyricsId lyr_id{};
    ItemId chord_el_id{};
    AccidentalId acc_id{};
    ItemId note_el_id{};
    ParenthesisId lp_id{};
    ParenthesisId rp_id{};
    {
        OwnedPtr<Chord> chord(Factory::create_chord(master.dummy()));
        chord->set_track(0);

        Note *note = Factory::create_note(chord.get());
        note->set_pitch(62);
        note->set_tpc_from_pitch();
        chord->add(note);
        note_id = EngravingObject::dom_handle(note);

        Accidental *acc = Factory::create_accidental(note);
        acc->set_accidental_type(AccidentalType::SHARP);
        note->add(acc);
        acc_id = EngravingObject::dom_handle(acc);

        Fingering *fing = Factory::create_fingering(note);
        note->add(fing);
        note_el_id = EngravingObject::dom_handle<EngravingItem>(fing);

        Chord *grace = Factory::create_chord(master.dummy());
        grace->set_note_type(NoteType::ACCIACCATURA);
        Note *grace_note = Factory::create_note(grace);
        grace_note->set_pitch(64);
        grace_note->set_tpc_from_pitch();
        grace->add(grace_note);
        chord->add(grace);
        grace_id = EngravingObject::dom_handle(grace);

        Articulation *artic = Factory::create_articulation(chord.get());
        artic->set_sym_id(SymId::ARTIC_STACCATO_ABOVE);
        chord->add(artic);
        artic_id = EngravingObject::dom_handle(artic);

        Arpeggio *arp = Factory::create_arpeggio(chord.get());
        chord->add(arp);
        arp_id = EngravingObject::dom_handle(arp);

        TremoloSingleChord *tsc = Factory::create_tremolo_single_chord(chord.get());
        chord->add(tsc);
        tsc_id = EngravingObject::dom_handle(tsc);

        Lyrics *lyr = Factory::create_lyrics(chord.get());
        chord->add(lyr);
        lyr_id = EngravingObject::dom_handle(lyr);

        ChordLine *cl = Factory::create_chord_line(chord.get());
        chord->add(cl);
        chord_el_id = EngravingObject::dom_handle<EngravingItem>(cl);

        Parenthesis *lp = Factory::create_parenthesis(note);
        lp->set_direction(DirectionH::LEFT);
        note->add(lp);
        lp_id = EngravingObject::dom_handle(lp);

        Parenthesis *rp = Factory::create_parenthesis(note);
        rp->set_direction(DirectionH::RIGHT);
        note->add(rp);
        rp_id = EngravingObject::dom_handle(rp);

        // Zero-copy DomHandleRange backing checks.
        EXPECT_EQ(chord->notes().handles().data(), chord->note_ids().data());
        EXPECT_EQ(chord->notes().front(), note);
        EXPECT_EQ(chord->grace_notes().handles().data(), chord->grace_note_ids().data());
        EXPECT_EQ(chord->grace_notes().front(), grace);
        EXPECT_EQ(chord->grace_notes_before().front(), grace);
        EXPECT_EQ(chord->articulations().handles().data(), chord->articulation_ids().data());
        EXPECT_EQ(chord->articulations().front(), artic);
        EXPECT_EQ(chord->arpeggio(), arp);
        EXPECT_EQ(chord->tremolo_single_chord(), tsc);
        EXPECT_EQ(chord->lyrics().handles().data(), chord->lyrics_ids().data());
        EXPECT_EQ(chord->lyrics().front(), lyr);
        EXPECT_EQ(chord->el().handles().data(), chord->el_ids().data());
        EXPECT_EQ(chord->el().front(), cl);
        EXPECT_EQ(note->accidental(), acc);
        EXPECT_EQ(note->el().handles().data(), note->el_ids().data());
        EXPECT_EQ(note->el().front(), fing);
        EXPECT_EQ(note->left_paren(), lp);
        EXPECT_EQ(note->right_paren(), rp);
        EXPECT_EQ(note->parentheses_mode(), ParenthesesMode::BOTH);
    }
    EXPECT_EQ(authored->total_live(), live_before_chord);
    EXPECT_EQ(master.resolve(note_id), nullptr);
    EXPECT_EQ(master.resolve(grace_id), nullptr);
    EXPECT_EQ(master.resolve(artic_id), nullptr);
    EXPECT_EQ(master.resolve(arp_id), nullptr);
    EXPECT_EQ(master.resolve(tsc_id), nullptr);
    EXPECT_EQ(master.resolve(lyr_id), nullptr);
    EXPECT_EQ(master.resolve(chord_el_id), nullptr);
    EXPECT_EQ(master.resolve(acc_id), nullptr);
    EXPECT_EQ(master.resolve(note_el_id), nullptr);
    EXPECT_EQ(master.resolve(lp_id), nullptr);
    EXPECT_EQ(master.resolve(rp_id), nullptr);

    // Generation bump on slot reuse prevents stale handle aliasing.
    {
        OwnedPtr<Arpeggio> reused_arp(Factory::create_arpeggio(master.dummy()));
        EXPECT_EQ(reused_arp->dom_id().index(), arp_id.index());
        EXPECT_EQ(reused_arp->dom_id().generation(), arp_id.generation() + 1u);
        EXPECT_EQ(master.resolve(arp_id), nullptr);
    }
    EXPECT_EQ(authored->total_live(), live_before_chord);

    // 2. Dual-mode LayoutPool handles on EngravingItem::left_paren and Lyrics::separator.
    {
        auto *lds = master.layout_data_store();
        ASSERT_NE(lds, nullptr);
        const uint64_t layout_live_before = lds->dom_pool().total_live();
        const uint64_t authored_live_before = authored->total_live();
        {
            OwnedPtr<Rest> rest(Factory::create_rest(master.dummy()));
            OwnedPtr<Lyrics> lyr(Factory::create_lyrics(master.dummy()));
            ParenthesisId layout_paren_id{};
            LyricsLineId layout_sep_id{};
            {
                ScopedLayoutAllocation layout_alloc(&master);
                Parenthesis *lp = Factory::create_parenthesis(rest.get());
                lp->set_direction(DirectionH::LEFT);
                lp->set_generated(true);
                ASSERT_TRUE(lp->dom_id().is_layout_pool());
                rest->add(lp);
                layout_paren_id = EngravingObject::dom_handle(lp);

                LyricsLine *sep = Factory::create_lyrics_line(lyr.get());
                ASSERT_TRUE(sep->dom_id().is_layout_pool());
                lyr->add(sep);
                layout_sep_id = EngravingObject::dom_handle(sep);
            }
            EXPECT_EQ(rest->left_paren(), master.resolve(layout_paren_id));
            EXPECT_EQ(lyr->separator(), master.resolve(layout_sep_id));
            EXPECT_EQ(lds->dom_pool().total_live(), layout_live_before + 2u);
        }
        EXPECT_EQ(authored->total_live(), authored_live_before);
        EXPECT_EQ(lds->dom_pool().total_live(), layout_live_before);
    }

    // 3. Rest::dead_slapped, FretDiagram::harmony, Trill::ornament, Ambitus, BarLine, BSymbol, FiguredBass, StaffText teardown.
    const uint64_t live_before_leaves = authored->total_live();
    HarmonyId harm_id{};
    OrnamentId orn_id{};
    {
        OwnedPtr<Rest> rest(Factory::create_rest(master.dummy()));
        DeadSlapped *ds = Factory::create_dead_slapped(rest.get());
        rest->add(ds);
        EXPECT_EQ(rest->dead_slapped(), ds);

        OwnedPtr<FretDiagram> fret(Factory::create_fret_diagram(master.dummy()));
        Harmony *harm = Factory::create_harmony(fret.get());
        fret->add(harm);
        harm_id = EngravingObject::dom_handle(harm);
        EXPECT_EQ(fret->harmony(), harm);

        OwnedPtr<Trill> trill(Factory::create_trill(master.dummy()));
        trill->set_trill_type(TrillType::TRILL_LINE);
        ASSERT_NE(trill->ornament(), nullptr);
        orn_id = trill->ornament_id();
        Accidental *orn_acc = Factory::create_accidental(trill->ornament());
        trill->ornament()->set_accidental_above(orn_acc);
        EXPECT_EQ(trill->accidental(), orn_acc);

        OwnedPtr<Ambitus> amb(Factory::create_ambitus(master.dummy()));
        ASSERT_NE(amb->top_accidental(), nullptr);
        ASSERT_NE(amb->bottom_accidental(), nullptr);

        OwnedPtr<BarLine> bl(Factory::create_bar_line(master.dummy()));
        Symbol *bl_sym = Factory::create_symbol(bl.get());
        bl->add(bl_sym);
        EXPECT_EQ(bl->el().front(), bl_sym);

        OwnedPtr<Symbol> sym(Factory::create_symbol(master.dummy()));
        Symbol *leaf = Factory::create_symbol(sym.get());
        sym->add(leaf);
        EXPECT_EQ(sym->leafs().front(), leaf);

        OwnedPtr<FiguredBass> fb(Factory::create_figured_bass(master.dummy()));
        FiguredBassItem *fbi = fb->create_item(0);
        fb->append_item(fbi);
        EXPECT_EQ(fb->items().front(), fbi);

        OwnedPtr<StaffText> st(Factory::create_staff_text(master.dummy()));
        SoundFlag *sf = Factory::create_sound_flag(st.get());
        st->add(sf);
        EXPECT_EQ(st->sound_flag(), sf);
    }
    EXPECT_EQ(authored->total_live(), live_before_leaves);
    EXPECT_EQ(master.resolve(harm_id), nullptr);
    EXPECT_EQ(master.resolve(orn_id), nullptr);

    {
        OwnedPtr<Harmony> reused_harm(Factory::create_harmony(master.dummy()));
        EXPECT_EQ(reused_harm->dom_id().index(), harm_id.index());
        EXPECT_EQ(reused_harm->dom_id().generation(), harm_id.generation() + 1u);
        EXPECT_EQ(master.resolve(harm_id), nullptr);

        OwnedPtr<Ornament> reused_orn(Factory::create_ornament(master.dummy()));
        EXPECT_EQ(reused_orn->dom_id().index(), orn_id.index());
        EXPECT_EQ(reused_orn->dom_id().generation(), orn_id.generation() + 1u);
        EXPECT_EQ(master.resolve(orn_id), nullptr);
    }
    EXPECT_EQ(authored->total_live(), live_before_leaves);
}

TEST(DomPool, ReleaseAllChunksPreservesMonotonicGenerations) {
    // 1. Direct TypedDomPool: generations continue monotonically across release_all_chunks().
    {
        TypedDomPool<PoolItem, 8> pool(ElementType::NOTE);
        const auto [id_a, ptr_a] = pool.emplace(1u, 1u);
        EXPECT_EQ(id_a.index(), 0u);
        EXPECT_EQ(id_a.generation(), 1u);
        pool.destroy(ptr_a, id_a.index());

        const auto [id_b, ptr_b] = pool.emplace(2u, 2u);
        EXPECT_EQ(id_b.index(), 0u);
        EXPECT_EQ(id_b.generation(), 2u);
        pool.destroy(ptr_b, id_b.index());

        ASSERT_TRUE(pool.release_all_chunks());
        EXPECT_EQ(pool.chunk_count(), 0u);

        const auto [id_c, ptr_c] = pool.emplace(3u, 3u);
        EXPECT_EQ(id_c.index(), 0u);
        EXPECT_GT(id_c.generation(), id_b.generation());
        EXPECT_EQ(pool.get(id_a), nullptr);
        EXPECT_EQ(pool.get(id_b), nullptr);
        EXPECT_EQ(pool.get(id_c), ptr_c);

        pool.destroy(ptr_c, id_c.index());
        EXPECT_TRUE(pool.release_all_chunks());
    }

    // 2. Score LayoutDataStore::clear(): handles captured before clear remain invalid after re-layout.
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

    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
    auto *lds = master.layout_data_store();
    ASSERT_NE(lds, nullptr);
    ASSERT_FALSE(master.pages().empty());
    ASSERT_FALSE(master.systems().empty());

    const DomHandle<Page> old_page_id{master.pages().front()->dom_id()};
    const DomHandle<System> old_sys_id{master.systems().front()->dom_id()};
    ASSERT_EQ(master.resolve(old_page_id), master.pages().front());
    ASSERT_EQ(master.resolve(old_sys_id), master.systems().front());

    lds->clear();
    EXPECT_EQ(lds->dom_pool().total_live(), 0u);
    EXPECT_EQ(master.resolve(old_page_id), nullptr);
    EXPECT_EQ(master.resolve(old_sys_id), nullptr);

    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));
    ASSERT_FALSE(master.pages().empty());
    ASSERT_FALSE(master.systems().empty());
    const DomHandle<Page> new_page_id{master.pages().front()->dom_id()};
    const DomHandle<System> new_sys_id{master.systems().front()->dom_id()};
    EXPECT_EQ(new_page_id.index(), old_page_id.index());
    EXPECT_EQ(new_sys_id.index(), old_sys_id.index());
    EXPECT_GT(new_page_id.generation(), old_page_id.generation());
    EXPECT_GT(new_sys_id.generation(), old_sys_id.generation());
    EXPECT_EQ(master.resolve(old_page_id), nullptr);
    EXPECT_EQ(master.resolve(old_sys_id), nullptr);
    EXPECT_EQ(lds->dom_pool().get(old_page_id), nullptr);
    EXPECT_EQ(lds->dom_pool().get(old_sys_id), nullptr);
    EXPECT_EQ(master.resolve(new_page_id), master.pages().front());
    EXPECT_EQ(master.resolve(new_sys_id), master.systems().front());
}

TEST(DomPool, ParentRemainsResolvableDuringTeardownForMeasureRangeInvalidation) {
    constexpr std::string_view xml = R"(<?xml version="1.0" encoding="UTF-8"?>
<museScore version="4.70"><Score><Division>480</Division>
<Part id="1"><Staff id="1"/><Instrument id="piano"><trackName>Piano</trackName></Instrument></Part>
<Staff id="1">
  <Measure>
    <LayoutBreak><subtype>line</subtype></LayoutBreak>
    <voice>
      <TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
      <Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
      <Rest><durationType>half</durationType></Rest>
      <Rest><durationType>quarter</durationType></Rest>
    </voice>
  </Measure>
  <Measure><voice>
    <Chord><durationType>quarter</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>
    <Rest><durationType>half</durationType></Rest>
    <Rest><durationType>quarter</durationType></Rest>
  </voice></Measure>
</Staff></Score></museScore>)";

    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);
    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));

    Measure *m1 = master.first_measure();
    Measure *m2 = m1 ? m1->next_measure() : nullptr;
    ASSERT_TRUE(m1 && m2);
    Segment *seg1 = m1->first(SegmentType::CHORD_REST);
    Segment *seg2 = m2->first(SegmentType::CHORD_REST);
    ASSERT_TRUE(seg1 && seg2);
    Chord *c1 = to_chord(seg1->element(0));
    Chord *c2 = to_chord(seg2->element(0));
    ASSERT_TRUE(c1 && c2);
    ASSERT_TRUE(c2->has_layout_data());
    ASSERT_TRUE(c2->ldata()->is_set_shape());
    ASSERT_FALSE(seg2->staff_shape(0).empty());

    // Detach c1 from seg1's slot without reparenting to dummy, then delete c1 directly.
    // While ~Chord() destroys its Note, c1 must remain resolvable so Note's LayoutDataStore::erase
    // resolves enclosing_measure_by_ownership() == m1 instead of falling back to whole-score invalidation.
    seg1->set_element(0, nullptr);
    ASSERT_EQ(c1->ownership_parent(), seg1);
    delete c1;

    EXPECT_TRUE(c2->ldata()->is_set_shape());
    EXPECT_FALSE(seg2->staff_shape(0).empty());
}

TEST(DomPool, RestoreMmRestSourcesMovesAllDisplayMeasureItems) {
    constexpr std::string_view xml = R"(<?xml version="1.0" encoding="UTF-8"?>
<museScore version="4.70"><Score><Division>480</Division>
<Style><createMultiMeasureRests>1</createMultiMeasureRests></Style>
<Part id="1"><Staff id="1"/><Instrument id="piano"><trackName>Piano</trackName></Instrument></Part>
<Staff id="1">
  <Measure><voice>
    <TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
    <Rest><durationType>measure</durationType><duration>4/4</duration></Rest>
  </voice></Measure>
  <Measure>
    <multiMeasureRest>2</multiMeasureRest>
    <Marker><markerType>segno</markerType><label>segno</label></Marker>
    <Marker><markerType>fine</markerType><label>fine</label></Marker>
    <Jump><subtype>dc</subtype><jumpTo>start</jumpTo><playUntil>end</playUntil></Jump>
    <LayoutBreak><subtype>line</subtype></LayoutBreak>
    <voice><Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice>
  </Measure>
  <Measure><voice>
    <Rest><durationType>measure</durationType><duration>4/4</duration></Rest>
  </voice></Measure>
</Staff></Score></museScore>)";

    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &master = master_of(**opened);

    Measure *first = master.first_measure();
    Measure *last = first ? first->next_measure() : nullptr;
    ASSERT_TRUE(first && last);
    EXPECT_EQ(first->mm_rest(), nullptr);

    int first_segno = 0;
    for (EngravingItem *item : first->el()) {
        if (item->is_marker() && to_marker(item)->marker_type() == MarkerType::SEGNO) ++first_segno;
    }
    EXPECT_EQ(first->el().size(), 1u);
    EXPECT_EQ(first_segno, 1);

    int last_fine = 0;
    int last_jump = 0;
    int last_break = 0;
    for (EngravingItem *item : last->el()) {
        if (item->is_marker() && to_marker(item)->marker_type() == MarkerType::FINE) ++last_fine;
        if (item->is_jump()) ++last_jump;
        if (item->is_layout_break() && to_layout_break(item)->layout_break_type() == LayoutBreakType::LINE) ++last_break;
    }
    EXPECT_EQ(last->el().size(), 3u);
    EXPECT_EQ(last_fine, 1);
    EXPECT_EQ(last_jump, 1);
    EXPECT_EQ(last_break, 1);
}

TEST(DomPool, StaveSharingDisplayLyricsUseLayoutPoolSeparators) {
    constexpr std::string_view xml = R"(<?xml version="1.0" encoding="UTF-8"?>
<museScore version="5.00"><Score><Division>480</Division>
<Style><enableStaveSharing>1</enableStaveSharing></Style>
<SharedPart><eid>A_A</eid><sharedPartEnabled>1</sharedPartEnabled>
  <Staff><eid>B_B</eid></Staff><Staff><eid>C_C</eid></Staff>
  <Instrument id="flute"><trackName>Flute</trackName><instrumentId>wind.flutes.flute</instrumentId></Instrument>
</SharedPart>
<Part><eid>D_D</eid><sharedPart>A_A</sharedPart><Staff><eid>E_E</eid></Staff>
  <Instrument id="flute"><trackName>Flute</trackName><instrumentId>wind.flutes.flute</instrumentId></Instrument>
</Part>
<Part><eid>F_F</eid><sharedPart>A_A</sharedPart><Staff><eid>G_G</eid></Staff>
  <Instrument id="flute"><trackName>Flute</trackName><instrumentId>wind.flutes.flute</instrumentId></Instrument>
</Part>
<Part><eid>H_H</eid><Staff><eid>I_I</eid></Staff>
  <Instrument id="oboe"><trackName>Oboe</trackName><instrumentId>wind.reed.oboe</instrumentId></Instrument>
</Part>
<Staff id="1">
  <Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig><Rest><durationType>measure</durationType></Rest></voice></Measure>
  <Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>
</Staff>
<Staff id="2">
  <Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig><Rest><durationType>measure</durationType></Rest></voice></Measure>
  <Measure><voice><Rest><durationType>measure</durationType></Rest></voice></Measure>
</Staff>
<Staff id="3">
  <Measure><voice>
    <TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
    <Chord><durationType>half</durationType><Lyrics><syllabic>begin</syllabic><text>hel</text></Lyrics><Note><pitch>72</pitch><tpc>14</tpc></Note></Chord>
    <Chord><durationType>half</durationType><Lyrics><syllabic>end</syllabic><text>lo</text></Lyrics><Note><pitch>74</pitch><tpc>16</tpc></Note></Chord>
  </voice></Measure>
  <Measure><voice>
    <Chord><durationType>half</durationType><Lyrics><ticks_f>1/2</ticks_f><text>ah</text></Lyrics><Note><pitch>72</pitch><tpc>14</tpc></Note></Chord>
    <Chord><durationType>half</durationType><Note><pitch>74</pitch><tpc>16</tpc></Note></Chord>
  </voice></Measure>
</Staff>
<Staff id="4">
  <Measure><voice>
    <TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
    <Chord><durationType>half</durationType><Lyrics><syllabic>begin</syllabic><text>hel</text></Lyrics><Note><pitch>72</pitch><tpc>14</tpc></Note></Chord>
    <Chord><durationType>half</durationType><Lyrics><syllabic>end</syllabic><text>lo</text></Lyrics><Note><pitch>74</pitch><tpc>16</tpc></Note></Chord>
  </voice></Measure>
  <Measure><voice>
    <Chord><durationType>half</durationType><Lyrics><ticks_f>1/2</ticks_f><text>ah</text></Lyrics><Note><pitch>72</pitch><tpc>14</tpc></Note></Chord>
    <Chord><durationType>half</durationType><Note><pitch>74</pitch><tpc>16</tpc></Note></Chord>
  </voice></Measure>
</Staff>
<Staff id="5">
  <Measure><voice>
    <TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
    <Chord><durationType>half</durationType><Lyrics><syllabic>begin</syllabic><text>so</text></Lyrics><Note><pitch>72</pitch><tpc>14</tpc></Note></Chord>
    <Chord><durationType>half</durationType><Lyrics><syllabic>end</syllabic><text>lo</text></Lyrics><Note><pitch>74</pitch><tpc>16</tpc></Note></Chord>
  </voice></Measure>
  <Measure><voice>
    <Chord><durationType>half</durationType><Lyrics><ticks_f>1/2</ticks_f><text>oh</text></Lyrics><Note><pitch>72</pitch><tpc>14</tpc></Note></Chord>
    <Chord><durationType>half</durationType><Note><pitch>74</pitch><tpc>16</tpc></Note></Chord>
  </voice></Measure>
</Staff>
</Score></museScore>)";

    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);
    ASSERT_TRUE(document.render({.format = engrave::RenderFormat::SVG}));

    int display_separators = 0;
    int authored_separators = 0;
    for (Measure *m = master.first_measure(); m; m = m->next_measure()) {
        for (Segment &seg : m->segments()) {
            if (!seg.is_chord_rest_type()) continue;
            if (seg.has_layout_data()) {
                for (EngravingItem *copy : seg.ldata()->display_copies) {
                    if (!copy || !copy->is_chord()) continue;
                    for (Lyrics *lyr : to_chord(copy)->lyrics()) {
                        EXPECT_TRUE(lyr->is_layout_owned());
                        if (LyricsLine *sep = lyr->separator()) {
                            ++display_separators;
                            EXPECT_TRUE(sep->is_layout_owned());
                            EXPECT_EQ(sep->pool_kind(), EngravingObject::PoolKind::LayoutPool);
                            EXPECT_EQ(sep->ownership_parent(), lyr);
                        }
                    }
                }
            }
            for (EngravingItem *el : seg.elist()) {
                if (!el || !el->is_chord()) continue;
                for (Lyrics *lyr : to_chord(el)->lyrics()) {
                    EXPECT_FALSE(lyr->is_layout_owned());
                    if (LyricsLine *sep = lyr->separator()) {
                        ++authored_separators;
                        EXPECT_FALSE(sep->is_layout_owned());
                        EXPECT_EQ(sep->pool_kind(), EngravingObject::PoolKind::AuthoredPool);
                    }
                }
            }
        }
    }
    EXPECT_GE(display_separators, 2);
    EXPECT_GE(authored_separators, 2);

    auto *lds = master.layout_data_store();
    ASSERT_NE(lds, nullptr);
    lds->clear();
    EXPECT_EQ(lds->dom_pool().total_live(), 0u);
}

TEST(DomPool, DoSetScoreSyncsMeasureAndChordCachedScorePointers) {
    constexpr std::string_view xml = R"(<?xml version="1.0" encoding="UTF-8"?>
<museScore version="4.70"><Score><Division>480</Division>
<Part id="1"><Staff id="1"/><Instrument id="piano"><trackName>Piano</trackName></Instrument></Part>
<Staff id="1">
  <Measure><voice>
    <TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>
    <Rest><durationType>measure</durationType><duration>4/4</duration></Rest>
  </voice></Measure>
</Staff></Score></museScore>)";

    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &document = **opened;
    auto &master = master_of(document);
    const auto outline = document.outline();
    ASSERT_TRUE(outline);
    ASSERT_TRUE(
        document.edit({loia::Vec<engrave::Op>::of(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(outline->parts.front().id)})}));
    ASSERT_EQ(master.excerpts().size(), 1u);
    Score *excerpt = master.excerpts().front()->excerpt_score();
    ASSERT_NE(excerpt, nullptr);
    ASSERT_EQ(excerpt->dom_pool(), master.dom_pool());

    OwnedPtr<Measure> m(Factory::create_measure(&master));
    MeasureNumber *mn = Factory::create_measure_number(m.get());
    m->set_measure_number(0, mn);

    Segment *seg = m->get_segment(SegmentType::CHORD_REST, Fraction(0, 1));
    Chord *ch = Factory::create_chord(seg);
    ch->set_track(0);
    Note *n = Factory::create_note(ch);
    n->set_pitch(60);
    n->set_tpc_from_pitch();
    ch->add(n);
    ch->add_note_parenthesis_info(NoteParenthesisInfo(loia::Vec<Note *>::of(n), false));
    seg->add(ch);

    ASSERT_EQ(m->score(), &master);
    ASSERT_EQ(m->mstaves()[0].score(), &master);
    ASSERT_EQ(ch->note_parentheses().front().score(), &master);

    // Reparenting triggers EngravingObject::do_set_score(excerpt) directly (bypassing Measure/Chord::set_score_impl).
    m->set_ownership_parent(excerpt);

    EXPECT_EQ(m->score(), excerpt);
    EXPECT_EQ(m->mstaves()[0].score(), excerpt);
    EXPECT_EQ(m->mstaves()[0].measure_number(), mn);
    EXPECT_EQ(mn->score(), excerpt);
    EXPECT_EQ(m->segments().first(), seg);
    EXPECT_EQ(seg->score(), excerpt);
    EXPECT_EQ(ch->score(), excerpt);
    ASSERT_EQ(ch->note_parentheses().size(), 1u);
    EXPECT_EQ(ch->note_parentheses().front().score(), excerpt);
    ASSERT_EQ(ch->note_parentheses().front().notes().size(), 1u);
    EXPECT_EQ(ch->note_parentheses().front().notes().front(), n);

    m.reset();
}
