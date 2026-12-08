/* SPDX-License-Identifier: GPL-3.0-only */

#include <cstdint>
#include <iterator>
#include <string>
#include <string_view>

#include <loia/hash_map.h>
#include <loia/vec.h>

#include "engraving/dom/accidental.h"
#include "engraving/dom/arpeggio.h"
#include "engraving/dom/articulation.h"
#include "engraving/dom/beam.h"
#include "engraving/dom/chord.h"
#include "engraving/dom/domid.h"
#include "engraving/dom/dummyparent.h"
#include "engraving/dom/dynamic.h"
#include "engraving/dom/excerpt.h"
#include "engraving/dom/factory.h"
#include "engraving/dom/glissando.h"
#include "engraving/dom/hairpin.h"
#include "engraving/dom/jump.h"
#include "engraving/dom/layoutbreak.h"
#include "engraving/dom/lyrics.h"
#include "engraving/dom/marker.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/measurenumber.h"
#include "engraving/dom/mmrest.h"
#include "engraving/dom/mmrestrange.h"
#include "engraving/dom/note.h"
#include "engraving/dom/page.h"
#include "engraving/dom/parenthesis.h"
#include "engraving/dom/part.h"
#include "engraving/dom/rangelock.h"
#include "engraving/dom/rest.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/slur.h"
#include "engraving/dom/spacer.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/stafftext.h"
#include "engraving/dom/system.h"
#include "engraving/dom/tie.h"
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

#if defined(__cpp_exceptions)
struct ThrowingPoolItem {
    uint64_t value = 0;

    ThrowingPoolItem(uint64_t v, bool fail) : value(v) {
        if (fail) throw std::runtime_error("pool construction failed");
    }
};
#endif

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

std::string single_staff_xml(std::string_view measures, std::string_view style = "") {
    std::string xml = R"(<?xml version="1.0" encoding="UTF-8"?>
<museScore version="4.70"><Score><Division>480</Division>)";
    if (!style.empty()) {
        xml += "<Style>";
        xml += style;
        xml += "</Style>";
    }
    xml += R"(<Part id="1"><Staff id="1"/><Instrument id="piano"><trackName>Piano</trackName></Instrument></Part>
<Staff id="1">)";
    xml += measures;
    xml += "</Staff></Score></museScore>";
    return xml;
}

constexpr std::string_view kQuarterChordMeasure =
    R"(<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>)"
    R"(<Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>)"
    R"(<Rest><durationType>half</durationType></Rest><Rest><durationType>quarter</durationType></Rest></voice></Measure>)";

constexpr std::string_view kTwoQuarterChordsMeasure =
    R"(<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>)"
    R"(<Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>)"
    R"(<Chord><durationType>quarter</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>)"
    R"(<Rest><durationType>half</durationType></Rest></voice></Measure>)";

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
#if defined(__cpp_exceptions)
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
#endif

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
    const std::string xml = single_staff_xml(R"(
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
  <Measure><voice><Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></Measure>)");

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
    const std::string xml = single_staff_xml(kQuarterChordMeasure);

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
    const std::string xml = single_staff_xml(
        R"(<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig><Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></Measure>)"
        R"(<Measure><voice><Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></Measure>)");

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

    const std::string xml = single_staff_xml(kTwoQuarterChordsMeasure);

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

TEST(DomPool, CrossRefHandlesGenerationalSafetyOnDestroyedEndpoints) {
    const std::string xml = single_staff_xml(
        std::string(kTwoQuarterChordsMeasure) +
        R"(<Measure><voice><Chord><durationType>whole</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord></voice></Measure>)");

    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &master = master_of(**opened);

    Measure *m1 = master.first_measure();
    Measure *m2 = m1 ? m1->next_measure() : nullptr;
    ASSERT_TRUE(m1 && m2);
    Segment *seg1 = m1->first(SegmentType::CHORD_REST);
    Segment *seg2 = seg1 ? seg1->next(SegmentType::CHORD_REST) : nullptr;
    ASSERT_TRUE(seg1 && seg2);
    Chord *c1 = to_chord(seg1->element(0));
    Chord *c2 = to_chord(seg2->element(0));
    ASSERT_TRUE(c1 && c2);
    Note *n1 = c1->up_note();
    Note *n2 = c2->up_note();
    ASSERT_TRUE(n1 && n2);

    // 1. Spanner / Tie / Glissando endpoints reject destroyed targets even after pool slot reuse.
    {
        Note *ephemeral_start = n1->clone();
        ephemeral_start->set_ownership_parent(master.dummy());
        const DomId old_start_id = ephemeral_start->dom_id();

        OwnedPtr<Slur> slur(Factory::create_slur(master.dummy()));
        slur->set_start_element(ephemeral_start);
        slur->set_end_element(n2);
        ASSERT_EQ(slur->start_element(), ephemeral_start);

        delete ephemeral_start;
        EXPECT_EQ(slur->start_element(), nullptr);
        EXPECT_EQ(slur->end_element(), n2);

        OwnedPtr<Note> recycled(n1->clone());
        recycled->set_ownership_parent(master.dummy());
        EXPECT_EQ(recycled->dom_id().index(), old_start_id.index());
        EXPECT_EQ(recycled->dom_id().generation(), old_start_id.generation() + 1u);
        EXPECT_EQ(slur->start_element(), nullptr);

        Tie *tie = Factory::create_tie(master.dummy());
        tie->set_start_element(n1);
        tie->set_end_element(n2);
        n1->set_tie_for(tie);
        n2->set_tie_back(tie);
        delete tie;
        EXPECT_EQ(n1->tie_for(), nullptr);
        EXPECT_EQ(n2->tie_back(), nullptr);

        Glissando *gliss = Factory::create_glissando(master.dummy());
        n1->add_spanner_for(gliss);
        n2->add_spanner_back(gliss);
        delete gliss;
        EXPECT_TRUE(n1->spanner_for().empty());
        EXPECT_TRUE(n2->spanner_back().empty());
    }

    // 2. Tuplet & Beam cross-pool handles reject destroyed and slot-recycled members.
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
        ASSERT_EQ(tc1->top_tuplet(), outer.get());

        const DomId old_tc1_id = tc1->dom_id();
        delete tc1;
        ASSERT_EQ(inner->elements().size(), 1u);
        EXPECT_EQ(inner->elements().front(), tc2);

        OwnedPtr<Chord> recycled_chord(c1->clone());
        recycled_chord->set_ownership_parent(master.dummy());
        EXPECT_EQ(recycled_chord->dom_id().index(), old_tc1_id.index());
        EXPECT_EQ(recycled_chord->dom_id().generation(), old_tc1_id.generation() + 1u);
        EXPECT_EQ(inner->elements().size(), 1u);

        delete inner;
        EXPECT_EQ(tc2->tuplet(), nullptr);
        EXPECT_TRUE(outer->elements().empty());

        Beam *layout_beam = [&] {
            ScopedLayoutAllocation layout_alloc(&master);
            return Factory::create_beam(&master);
        }();
        ASSERT_TRUE(layout_beam->dom_id().is_layout_pool());
        OwnedPtr<Chord> layout_bc(c2->clone_layout());
        layout_bc->set_ownership_parent(master.dummy());
        layout_beam->add(tc2);
        layout_beam->add(layout_bc.get());
        delete tc2;
        ASSERT_EQ(layout_beam->elements().size(), 1u);
        EXPECT_EQ(layout_beam->elements().front(), layout_bc.get());
        delete layout_beam;
        EXPECT_EQ(layout_bc->authored_beam(), nullptr);
    }

    // 3. LayoutData HairpinId (Dynamic) and Score-level RangeLock MeasureBaseId survive slot reuse.
    {
        OwnedPtr<Dynamic> dyn(Factory::create_dynamic(seg2));
        dyn->set_track(0);
        Hairpin *left_hp = Factory::create_hairpin(master.dummy());
        left_hp->set_track(0);
        left_hp->set_tick(seg1->tick());
        left_hp->set_tick2(seg2->tick());
        master.add_spanner(left_hp);

        dyn->find_adjacent_hairpins();
        ASSERT_EQ(dyn->left_hairpin(), left_hp);
        const DomId old_hp_id = left_hp->dom_id();
        master.remove_spanner(left_hp);
        delete left_hp;
        EXPECT_EQ(dyn->left_hairpin(), nullptr);

        OwnedPtr<Hairpin> recycled_hp(Factory::create_hairpin(master.dummy()));
        EXPECT_EQ(recycled_hp->dom_id().index(), old_hp_id.index());
        EXPECT_EQ(recycled_hp->dom_id().generation(), old_hp_id.generation() + 1u);
        EXPECT_EQ(dyn->left_hairpin(), nullptr);

        Measure *ephemeral_m = Factory::create_measure(&master);
        ephemeral_m->set_tick(m2->end_tick());
        const DomId old_m_id = ephemeral_m->dom_id();
        RangeLock lock(m2, ephemeral_m);
        master.add_system_lock(lock);
        ASSERT_EQ(master.system_locks()->all_locks().size(), 1u);

        delete ephemeral_m;
        EXPECT_EQ(lock.end_mb(), nullptr);
        EXPECT_TRUE(master.system_locks()->all_locks().empty());

        OwnedPtr<Measure> recycled_m(Factory::create_measure(&master));
        EXPECT_EQ(recycled_m->dom_id().index(), old_m_id.index());
        EXPECT_EQ(recycled_m->dom_id().generation(), old_m_id.generation() + 1u);
        EXPECT_EQ(lock.end_mb(), nullptr);
        master.clear_system_locks();
    }
}

TEST(DomPool, ScoreHandlesMStaffMoveLayoutDualModeAndCompositeTeardown) {
    static_assert(std::random_access_iterator<DomHandleRange<EngravingItem>::Iterator>);

    const std::string xml = single_staff_xml(kQuarterChordMeasure);
    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &master = master_of(**opened);
    DomPoolStore *authored = master.dom_pool();
    ASSERT_NE(authored, nullptr);

    // 1. Score DomId registration for MasterScore and Excerpt Score, plus generation bump on teardown.
    const ScoreId master_id = EngravingObject::dom_handle<Score>(&master);
    ASSERT_FALSE(master_id.is_null());
    EXPECT_EQ(master_id.type(), ElementType::SCORE);
    EXPECT_EQ(master.resolve(master_id), &master);
    EXPECT_EQ(master.resolve(MasterScoreId{master_id.id}), &master);
    EXPECT_EQ(master.resolve(ObjectId{master_id.id}), &master);

    Score *excerpt1 = master.create_score();
    const ScoreId ex1_id = EngravingObject::dom_handle<Score>(excerpt1);
    ASSERT_FALSE(ex1_id.is_null());
    EXPECT_NE(ex1_id, master_id);
    EXPECT_EQ(master.resolve(ex1_id), excerpt1);
    EXPECT_EQ(excerpt1->resolve(master_id), &master);
    EXPECT_EQ(excerpt1->resolve(MasterScoreId{ex1_id.id}), nullptr);
    EXPECT_EQ(excerpt1->dummy()->ownership_parent(), excerpt1);

    delete excerpt1;
    EXPECT_EQ(master.resolve(ex1_id), nullptr);

    Score *excerpt2 = master.create_score();
    const ScoreId ex2_id = EngravingObject::dom_handle<Score>(excerpt2);
    EXPECT_EQ(ex2_id.index(), ex1_id.index());
    EXPECT_EQ(ex2_id.generation(), ex1_id.generation() + 1u);
    EXPECT_EQ(master.resolve(ex2_id), excerpt2);
    EXPECT_EQ(master.resolve(ex1_id), nullptr);
    delete excerpt2;

    // 2. MStaff value-move construction, move-assignment, and teardown via handles with zero pool leaks.
    Measure *m1 = master.first_measure();
    ASSERT_NE(m1, nullptr);
    const uint64_t live_before_mstaff = authored->total_live();
    {
        MeasureNumber *mn = Factory::create_measure_number(m1);
        MMRestRange *mmr = Factory::create_mm_rest_range(m1);
        Spacer *sp_up = Factory::create_spacer(m1);
        Spacer *sp_dn = Factory::create_spacer(m1);
        EXPECT_EQ(authored->total_live(), live_before_mstaff + 4u);

        MStaff ms1(&master);
        ms1.set_measure_number(mn);
        ms1.set_mm_range_text(mmr);
        ms1.set_vspacer_up(sp_up);
        ms1.set_vspacer_down(sp_dn);

        MStaff ms2(loia::move(ms1));
        EXPECT_EQ(ms1.measure_number(), nullptr);
        EXPECT_EQ(ms1.vspacer_up(), nullptr);
        EXPECT_EQ(ms2.measure_number(), mn);
        EXPECT_EQ(ms2.mm_range_text(), mmr);
        EXPECT_EQ(ms2.vspacer_up(), sp_up);
        EXPECT_EQ(ms2.vspacer_down(), sp_dn);

        MStaff ms3(&master);
        Spacer *replaced_up = Factory::create_spacer(m1);
        const SpacerId replaced_id = EngravingObject::dom_handle(replaced_up);
        ms3.set_vspacer_up(replaced_up);
        ms3 = loia::move(ms2);
        EXPECT_EQ(master.resolve(replaced_id), nullptr);
        EXPECT_EQ(authored->total_live(), live_before_mstaff + 4u);
        EXPECT_EQ(ms3.measure_number(), mn);
        EXPECT_EQ(ms3.vspacer_down(), sp_dn);
    }
    EXPECT_EQ(authored->total_live(), live_before_mstaff);

    // 3. Dual-mode LayoutPool handles on EngravingItem::left_paren and Lyrics::separator.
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

    // 4. Composite Chord tree teardown, zero-copy DomHandleRange backing, and slot generation bump.
    const uint64_t live_before_chord = authored->total_live();
    NoteId note_id{};
    ChordId grace_id{};
    ArpeggioId arp_id{};
    AccidentalId acc_id{};
    ParenthesisId lp_id{};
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

        Parenthesis *lp = Factory::create_parenthesis(note);
        lp->set_direction(DirectionH::LEFT);
        note->add(lp);
        lp_id = EngravingObject::dom_handle(lp);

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

        Arpeggio *arp = Factory::create_arpeggio(chord.get());
        chord->add(arp);
        arp_id = EngravingObject::dom_handle(arp);

        Lyrics *lyr = Factory::create_lyrics(chord.get());
        chord->add(lyr);

        EXPECT_EQ(chord->notes().handles().data(), chord->note_ids().data());
        EXPECT_EQ(chord->grace_notes().handles().data(), chord->grace_note_ids().data());
        EXPECT_EQ(chord->articulations().handles().data(), chord->articulation_ids().data());
        EXPECT_EQ(chord->lyrics().handles().data(), chord->lyrics_ids().data());
        EXPECT_EQ(chord->arpeggio(), arp);
        EXPECT_EQ(note->accidental(), acc);
        EXPECT_EQ(note->left_paren(), lp);
    }
    EXPECT_EQ(authored->total_live(), live_before_chord);
    EXPECT_EQ(master.resolve(note_id), nullptr);
    EXPECT_EQ(master.resolve(grace_id), nullptr);
    EXPECT_EQ(master.resolve(arp_id), nullptr);
    EXPECT_EQ(master.resolve(acc_id), nullptr);
    EXPECT_EQ(master.resolve(lp_id), nullptr);

    {
        OwnedPtr<Arpeggio> reused_arp(Factory::create_arpeggio(master.dummy()));
        EXPECT_EQ(reused_arp->dom_id().index(), arp_id.index());
        EXPECT_EQ(reused_arp->dom_id().generation(), arp_id.generation() + 1u);
        EXPECT_EQ(master.resolve(arp_id), nullptr);
    }
    EXPECT_EQ(authored->total_live(), live_before_chord);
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
    const std::string xml = single_staff_xml(kQuarterChordMeasure);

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
    const std::string xml = single_staff_xml(
        R"(<Measure><LayoutBreak><subtype>line</subtype></LayoutBreak><voice>)"
        R"(<TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>)"
        R"(<Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>)"
        R"(<Rest><durationType>half</durationType></Rest><Rest><durationType>quarter</durationType></Rest></voice></Measure>)"
        R"(<Measure><voice><Chord><durationType>quarter</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>)"
        R"(<Rest><durationType>half</durationType></Rest><Rest><durationType>quarter</durationType></Rest></voice></Measure>)");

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
    const std::string xml = single_staff_xml(
        R"(<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig><Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></Measure>)"
        R"(<Measure><multiMeasureRest>2</multiMeasureRest>)"
        R"(<Marker><markerType>segno</markerType><label>segno</label></Marker>)"
        R"(<Marker><markerType>fine</markerType><label>fine</label></Marker>)"
        R"(<Jump><subtype>dc</subtype><jumpTo>start</jumpTo><playUntil>end</playUntil></Jump>)"
        R"(<LayoutBreak><subtype>line</subtype></LayoutBreak>)"
        R"(<voice><Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></Measure>)"
        R"(<Measure><voice><Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></Measure>)",
        "<createMultiMeasureRests>1</createMultiMeasureRests>");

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
    const std::string xml = single_staff_xml(
        R"(<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig><Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></Measure>)");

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

TEST(DomPool, PoolLookupViewStaysSyncedAcrossGrowthReuseRollbackAndRelease) {
    PoolLookupView view{};
    TypedDomPool<PoolItem, 8> pool(ElementType::NOTE, false);
    pool.bind_lookup_view(&view);

    // Grow across 10 chunks (80 slots) to force multiple chunk_ptrs_ reallocations.
    loia::Vec<loia::Pair<DomId, PoolItem *>> live;
    for (uint64_t i = 0; i < 80; ++i) {
        auto [id, ptr] = pool.emplace(i * 10u + 1u, i);
        live.push_back({id, ptr});
        EXPECT_EQ(view.lookup_raw(id), static_cast<void *>(ptr));
        EXPECT_EQ(view.lookup_raw_fixed<8>(id), static_cast<void *>(ptr));
    }
    EXPECT_EQ(view.next_fresh, 80u);

    // Destroy every second item and verify stale-generation rejection via PoolLookupView.
    loia::Vec<DomId> destroyed_ids;
    for (loia::usize i = 0; i < live.size(); i += 2) {
        pool.destroy(live[i].second, live[i].first.index());
        destroyed_ids.push_back(live[i].first);
        EXPECT_EQ(view.lookup_raw(live[i].first), nullptr);
        EXPECT_EQ(view.lookup_raw_fixed<8>(live[i].first), nullptr);
    }

    // Capture snapshot at 10 chunks / 40 live items, then grow to 16 chunks and restore (shrink).
    auto snap = pool.capture_snapshot();
    loia::Vec<loia::Pair<DomId, PoolItem *>> post_snap;
    for (uint64_t i = 0; i < 90; ++i) {
        auto [id, ptr] = pool.emplace(9000u + i, i);
        post_snap.push_back({id, ptr});
        EXPECT_EQ(view.lookup_raw(id), static_cast<void *>(ptr));
        EXPECT_EQ(view.lookup_raw_fixed<8>(id), static_cast<void *>(ptr));
    }
    EXPECT_GT(view.next_fresh, 80u);

    pool.restore_snapshot(loia::move(snap));
    EXPECT_EQ(view.next_fresh, 80u);
    for (DomId stale : destroyed_ids) {
        EXPECT_EQ(view.lookup_raw(stale), nullptr);
        EXPECT_EQ(view.lookup_raw_fixed<8>(stale), nullptr);
    }
    for (loia::usize i = 1; i < live.size(); i += 2) {
        void *raw = view.lookup_raw(live[i].first);
        ASSERT_NE(raw, nullptr);
        EXPECT_EQ(raw, view.lookup_raw_fixed<8>(live[i].first));
        EXPECT_EQ(static_cast<PoolItem *>(raw)->value, i * 10u + 1u);
    }
    for (const auto &[id, _] : post_snap) {
        if (id.index() >= 80u) {
            EXPECT_EQ(view.lookup_raw(id), nullptr);
            EXPECT_EQ(view.lookup_raw_fixed<8>(id), nullptr);
        }
    }

    // Destroy remaining live items, release all chunks, verify empty view, then re-allocate.
    for (loia::usize i = 1; i < live.size(); i += 2) {
        pool.destroy(live[i].second, live[i].first.index());
    }
    EXPECT_TRUE(pool.release_all_chunks());
    EXPECT_EQ(view.next_fresh, 0u);
    EXPECT_EQ(view.lookup_raw(live[1].first), nullptr);

    auto [fresh_id, fresh_ptr] = pool.emplace(4242u, 7u);
    EXPECT_EQ(view.lookup_raw(fresh_id), static_cast<void *>(fresh_ptr));
    EXPECT_EQ(view.lookup_raw_fixed<8>(fresh_id), static_cast<void *>(fresh_ptr));
    pool.destroy(fresh_ptr, fresh_id.index());
    EXPECT_TRUE(pool.release_all_chunks());
}

TEST(DomPool, DomPoolStoreInlineViewsRejectSentinelsAndMatchLiveObjects) {
    const std::string xml = single_staff_xml(kTwoQuarterChordsMeasure);
    auto opened = g_engine->open(as_bytes(xml));
    ASSERT_TRUE(opened) << opened.error().message.c_str();
    auto &master = master_of(**opened);
    const DomPoolStore *pool = master.dom_pool();
    ASSERT_NE(pool, nullptr);

    // Sentinel types have unbound (next_fresh == 0) views and resolve to nullptr.
    EXPECT_EQ(pool->get_object(DomId::make(1u, 1u, ElementType::INVALID)), nullptr);
    EXPECT_EQ(pool->get_object(DomId::make(1u, 1u, ElementType::SCORE)), nullptr);
    EXPECT_EQ(pool->get_object(DomId::make(1u, 1u, ElementType::STEM)), nullptr);

    Measure *m = master.first_measure();
    ASSERT_NE(m, nullptr);
    EXPECT_EQ(pool->get_concrete<Measure>(m->dom_id()), m);
    EXPECT_EQ(pool->get_object(m->dom_id()), static_cast<EngravingObject *>(m));
    EXPECT_EQ(pool->view_for<Measure>().lookup_raw_fixed<DomPoolTypeTraits<Measure>::chunk_size>(m->dom_id()), static_cast<void *>(m));

    // Wrong concrete type tag must fail get_concrete<T>.
    EXPECT_EQ(pool->get_concrete<Note>(m->dom_id()), nullptr);
    // Layout pool bit mismatch must fail authored pool lookup.
    const DomId layout_fake = DomId::make(m->dom_id().index() + 1u, m->dom_id().generation(), ElementType::MEASURE, true);
    EXPECT_EQ(pool->get_concrete<Measure>(layout_fake), nullptr);
    EXPECT_EQ(pool->get_object(layout_fake), nullptr);
}
