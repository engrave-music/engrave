/* SPDX-License-Identifier: GPL-3.0-only */

#include <loia/macros/test.h>
#if defined(__has_include) && __has_include(<__iterator/concepts.h>)
#include <__iterator/concepts.h>
#else
#include <iterator>
#endif

import loia;
import loia.test;
import engrave;
import engrave.score.editing;
import engrave.score.types;
import engrave.score.dom;
import engrave.render;
import engrave.test_core;

using namespace read_test;
using namespace engrave::score;

namespace {

struct PoolItem {
    loia::u64 value = 0;
    loia::u64 tag = 0;

    explicit PoolItem(loia::u64 v, loia::u64 t = 0) noexcept : value(v), tag(t) {}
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

loia::String single_staff_xml(loia::StrView measures, loia::StrView style = "") {
    loia::String xml = R"(<?xml version="1.0" encoding="UTF-8"?>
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

constexpr loia::StrView kQuarterChordMeasure =
    R"(<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>)"
    R"(<Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>)"
    R"(<Rest><durationType>half</durationType></Rest><Rest><durationType>quarter</durationType></Rest></voice></Measure>)";

constexpr loia::StrView kTwoQuarterChordsMeasure =
    R"(<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>)"
    R"(<Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>)"
    R"(<Chord><durationType>quarter</durationType><Note><pitch>62</pitch><tpc>16</tpc></Note></Chord>)"
    R"(<Rest><durationType>half</durationType></Rest></voice></Measure>)";

} // namespace

TEST("DomPool/FactoryRequiresScoreStorage") {
    CHECK_DEATH(loia::ignore = Factory::create_beam(nullptr), "DOM allocation requires a score");
}

TEST("DomPool/DomIdAndDomHandlePackingUpcastDowncastAndHash") {
    DomId null_id{};
    CHECK(null_id.is_null());
    CHECK(!(static_cast<bool>(null_id)));

    const DomId packed = DomId::make(42u, 0x00ABCDEFull, ElementType::NOTE);
    CHECK(!packed.is_null());
    CHECK((static_cast<bool>(packed)));
    CHECK(packed.slot == 42u);
    CHECK(packed.index() == 41u);
    CHECK(packed.generation() == 0x00ABCDEFull);
    CHECK(packed.type() == ElementType::NOTE);

    const NoteId note_h{packed};
    const ItemId item_h = note_h;
    const ObjectId obj_h = item_h;
    CHECK(obj_h.id == packed);
    CHECK((obj_h.as<EngravingItem>()) == item_h);
    CHECK((item_h.as<Note>()) == note_h);

    const ChordId chord_h{DomId::make(7u, 3u, ElementType::CHORD)};
    const ChordRestId cr_h = chord_h;
    CHECK(cr_h.id == chord_h.id);
    CHECK((cr_h.as<Chord>()) == chord_h);

    const TieId tie_h{DomId::make(2u, 1u, ElementType::TIE)};
    const SpannerId span_h = tie_h;
    CHECK(span_h.id == tie_h.id);

    const MeasureId meas_h{DomId::make(9u, 5u, ElementType::MEASURE)};
    const MeasureBaseId mb_h = meas_h;
    CHECK(mb_h.id == meas_h.id);

    const DomId smaller = DomId::make(1u, 1u, ElementType::NOTE);
    const DomId larger = DomId::make(2u, 1u, ElementType::NOTE);
    CHECK(smaller < larger);
    CHECK(smaller != larger);

    loia::HashMap<DomId, loia::u32> id_map;
    id_map.emplace(packed, 100u);
    id_map.emplace(smaller, 200u);
    CHECK(id_map.find(packed)->second == 100u);
    CHECK(id_map.find(smaller)->second == 200u);

    loia::HashMap<NoteId, loia::u32> handle_map;
    handle_map.emplace(note_h, 77u);
    CHECK(handle_map.find(note_h)->second == 77u);
}

TEST("DomPool/TypedDomPoolPointerStabilityReuseGenerationAndSaturation") {
    TypedDomPool<PoolItem, 16> pool(ElementType::NOTE);
    constexpr loia::usize count = 250;
    loia::Vec<loia::Pair<DomId, PoolItem *>> items;
    items.reserve(count);

    for (loia::usize i = 0; i < count; ++i) {
        auto pair = pool.emplace(i * 10u, i);
        CHECK(pair.first.type() == ElementType::NOTE);
        CHECK(pair.first.generation() == 1u);
        CHECK(pair.first.index() == (static_cast<loia::u32>(i)));
        items.push_back(pair);
    }
    CHECK(pool.live_count() == count);
    CHECK(pool.chunk_count() == (count + 15u) / 16u);

    // Every pointer allocated before growth must stay at its exact address and value.
    for (loia::usize i = 0; i < count; ++i) {
        PoolItem *resolved = pool.get(items[i].first);
        REQUIRE(resolved == items[i].second);
        CHECK(resolved->value == i * 10u);
        CHECK(resolved->tag == i);
    }

    // Wrong ElementType tag in DomId is rejected.
    const DomId wrong_type = DomId::make(items[0].first.slot, items[0].first.generation(), ElementType::CHORD);
    CHECK(pool.get(wrong_type) == nullptr);

    // Destroy slot 5 -> stale handle rejected; reuse bumps generation to 2 at the same address.
    const auto [old_id, old_ptr] = items[5];
    pool.destroy(old_ptr, old_id.index());
    CHECK(pool.live_count() == count - 1);
    CHECK(pool.get(old_id) == nullptr);

    const auto [reused_id, reused_ptr] = pool.emplace(9999u, 5u);
    CHECK(reused_ptr == old_ptr);
    CHECK(reused_id.index() == old_id.index());
    CHECK(reused_id.generation() == 2u);
    CHECK(pool.get(old_id) == nullptr);
    CHECK(pool.get(reused_id) == reused_ptr);
    items[5] = {reused_id, reused_ptr};

    // 24-bit generation saturation: destroying a slot at 0x00FFFFFF must NEVER recycle it.
    const auto [sat_orig_id, sat_ptr] = items[12];
    pool.set_generation_for_test(sat_orig_id.index(), DomId::max_generation);
    const DomId sat_id = DomId::make(sat_orig_id.slot, DomId::max_generation, ElementType::NOTE);
    REQUIRE(pool.get(sat_id) == sat_ptr);
    pool.destroy(sat_ptr, sat_id.index());
    CHECK(pool.get(sat_id) == nullptr);

    const auto [after_sat_id, after_sat_ptr] = pool.emplace(12345u, 999u);
    CHECK(after_sat_id.index() != sat_id.index());
    CHECK(after_sat_ptr != sat_ptr);
    CHECK(after_sat_id.index() == (static_cast<loia::u32>(count)));
    CHECK(after_sat_id.generation() == 1u);
    items[12] = {after_sat_id, after_sat_ptr};

    // for_each_live visits every live slot exactly once.
    loia::usize visited = 0;
    pool.for_each_live([&](DomId id, PoolItem &item) {
        CHECK(pool.get(id) == &item);
        ++visited;
    });
    CHECK(visited == count);

    for (const auto &[id, ptr] : items) {
        pool.destroy(ptr, id.index());
    }
    CHECK(pool.empty());
    CHECK(pool.release_all_chunks());
    CHECK(pool.chunk_count() == 0u);
}

TEST("DomPool/TypedDomPoolExceptionSafetyAndReentrantDtor") {
    {
        ReentrantPoolState state{};
        ReentrantPool pool(ElementType::CHORD);
        state.pool = &pool;
        const auto [id, ptr] = pool.emplace(&state, true);
        state.dying_id = id;
        pool.destroy(ptr, id.index());

        CHECK(state.dying_visible_in_dtor);
        CHECK(!state.dying_in_for_each_live);
        CHECK(!state.released_in_dtor);
        CHECK(pool.get(id) == nullptr);
        CHECK(state.destroyed == 1u);
        REQUIRE(state.spawned.size() == 40u);
        // None of the re-entrant allocations may reuse the still-destroying slot 0.
        for (const auto &[sid, sptr] : state.spawned) {
            CHECK(sid.index() != id.index());
            CHECK(pool.get(sid) == sptr);
        }
        // Only after ~T() returns is slot 0 published to the free list with bumped generation.
        const auto [next_id, next_ptr] = pool.emplace(&state, false);
        CHECK(next_id.index() == id.index());
        CHECK(next_id.generation() == 2u);
        CHECK(next_ptr == ptr);

        pool.destroy(next_ptr, next_id.index());
        for (const auto &[sid, sptr] : state.spawned) {
            pool.destroy(sptr, sid.index());
        }
        CHECK(pool.empty());
        CHECK(pool.release_all_chunks());
    }
}

TEST("DomPool/ScoreExcerptAndLayoutPoolsResolveConcreteAndBaseHandles") {
    const loia::String xml = single_staff_xml(R"(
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
    REQUIRE(opened, "{}", opened.error().message.c_str());
    auto &document = **opened;
    auto &master = master_of(document);
    DomPoolStore *authored = master.dom_pool();
    REQUIRE(authored != nullptr);
    CHECK(authored->total_live() > 0u);

    // Authored objects live in MasterScore::dom_pool_ and resolve via concrete and base handles.
    Measure *m1 = master.first_measure();
    REQUIRE(m1 != nullptr);
    CHECK(m1->pool_kind() == EngravingObject::PoolKind::AuthoredPool);
    CHECK(authored->get(MeasureId{m1->dom_id()}) == m1);
    CHECK(authored->get(MeasureBaseId{m1->dom_id()}) == m1);
    CHECK(authored->get(ItemId{m1->dom_id()}) == m1);
    CHECK(authored->get(ObjectId{m1->dom_id()}) == m1);
    CHECK(authored->get(NoteId{m1->dom_id()}) == nullptr);

    Segment *cr_seg = m1->first(SegmentType::CHORD_REST);
    REQUIRE(cr_seg != nullptr);
    CHECK(cr_seg->pool_kind() == EngravingObject::PoolKind::AuthoredPool);
    CHECK(authored->get(SegmentId{cr_seg->dom_id()}) == cr_seg);

    Chord *chord = to_chord(cr_seg->element(0));
    REQUIRE(chord != nullptr);
    CHECK(chord->pool_kind() == EngravingObject::PoolKind::AuthoredPool);
    CHECK(authored->get(ChordId{chord->dom_id()}) == chord);
    CHECK(authored->get(ChordRestId{chord->dom_id()}) == chord);

    Note *note = chord->up_note();
    REQUIRE(note != nullptr);
    CHECK(note->pool_kind() == EngravingObject::PoolKind::AuthoredPool);
    CHECK(authored->get(NoteId{note->dom_id()}) == note);

    Tie *tie = note->tie_for();
    REQUIRE(tie != nullptr);
    CHECK(tie->pool_kind() == EngravingObject::PoolKind::AuthoredPool);
    CHECK(authored->get(TieId{tie->dom_id()}) == tie);
    CHECK(authored->get(SpannerId{tie->dom_id()}) == tie);

    Part *part = master.parts().front();
    REQUIRE(part != nullptr);
    CHECK(part->pool_kind() == EngravingObject::PoolKind::AuthoredPool);
    CHECK(authored->get(PartId{part->dom_id()}) == part);
    CHECK(authored->get(ObjectId{part->dom_id()}) == part);
    CHECK(authored->get(ItemId{part->dom_id()}) == nullptr);

    Staff *staff = master.staff(0);
    REQUIRE(staff != nullptr);
    CHECK(staff->pool_kind() == EngravingObject::PoolKind::AuthoredPool);
    CHECK(authored->get(StaffId{staff->dom_id()}) == staff);

    // Cloning must assign a fresh DomId rather than copying the source's pool identity.
    {
        OwnedPtr<Chord> authored_clone(chord->clone());
        REQUIRE(authored_clone.get() != nullptr);
        CHECK(authored_clone->pool_kind() == EngravingObject::PoolKind::AuthoredPool);
        CHECK(authored_clone->dom_id() != chord->dom_id());
        const ChordId clone_id{authored_clone->dom_id()};
        const NoteId clone_note_id{authored_clone->up_note()->dom_id()};
        CHECK(authored->get(clone_id) == authored_clone.get());
        CHECK(authored->get(clone_note_id) == authored_clone->up_note());
        authored_clone.reset();
        CHECK(authored->get(clone_id) == nullptr);
        CHECK(authored->get(clone_note_id) == nullptr);
    }

    // Layout items live in LayoutDataStore::dom_pool() (PoolKind::LayoutPool).
    REQUIRE(document.render({.format = engrave::RenderFormat::SVG}));
    auto *lds = master.layout_data_store();
    REQUIRE(lds != nullptr);
    const DomPoolStore &layout_pool = lds->dom_pool();
    CHECK(layout_pool.total_live() > 0u);

    REQUIRE(!master.pages().empty());
    Page *page = master.pages().front();
    CHECK(page->pool_kind() == EngravingObject::PoolKind::LayoutPool);
    CHECK(layout_pool.get(DomHandle<Page>{page->dom_id()}) == page);
    CHECK(authored->get(DomHandle<Page>{page->dom_id()}) == nullptr);

    REQUIRE(!master.systems().empty());
    System *sys = master.systems().front();
    CHECK(sys->pool_kind() == EngravingObject::PoolKind::LayoutPool);
    CHECK(layout_pool.get(DomHandle<System>{sys->dom_id()}) == sys);

    REQUIRE(!lds->score_output().beams.empty());
    Beam *beam = lds->score_output().beams.front();
    CHECK(beam->pool_kind() == EngravingObject::PoolKind::LayoutPool);
    CHECK(layout_pool.get(BeamId{beam->dom_id()}) == beam);

    // clone_layout places the cloned subtree in LayoutPool.
    {
        OwnedPtr<Chord> layout_clone(chord->clone_layout());
        REQUIRE(layout_clone.get() != nullptr);
        CHECK(layout_clone->pool_kind() == EngravingObject::PoolKind::LayoutPool);
        CHECK(layout_clone->up_note()->pool_kind() == EngravingObject::PoolKind::LayoutPool);
        const ChordId lc_id{layout_clone->dom_id()};
        CHECK(layout_pool.get(lc_id) == layout_clone.get());
        layout_clone.reset();
        CHECK(layout_pool.get(lc_id) == nullptr);
    }

    // Generate an excerpt: its authored DOM shares MasterScore::dom_pool_, while its layout pool is separate.
    const auto outline = document.outline();
    REQUIRE(outline);
    REQUIRE(document.edit({loia::Vec<engrave::Op>::of(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(outline->parts.front().id)})}));
    REQUIRE(master.excerpts().size() == 1u);
    Score *excerpt = master.excerpts().front()->excerpt_score();
    REQUIRE(excerpt != nullptr);
    CHECK(excerpt->dom_pool() == authored);
    Measure *ex_m1 = excerpt->first_measure();
    REQUIRE(ex_m1 != nullptr);
    CHECK(ex_m1->pool_kind() == EngravingObject::PoolKind::AuthoredPool);
    CHECK(authored->get(MeasureId{ex_m1->dom_id()}) == ex_m1);

    excerpt->ensure_layout();
    auto *ex_lds = excerpt->layout_data_store();
    REQUIRE(ex_lds != nullptr);
    CHECK(ex_lds->dom_pool().total_live() > 0u);
    // Excerpt enables CREATE_MULTI_MEASURE_RESTS -> check MMRest resolves via RestId (non-leaf base).
    bool found_mmrest = false;
    for (Measure *m = excerpt->first_measure(); m; m = m->next_measure()) {
        if (Measure *mmr = m->mm_rest()) {
            CHECK(mmr->pool_kind() == EngravingObject::PoolKind::LayoutPool);
            CHECK(ex_lds->dom_pool().get(MeasureId{mmr->dom_id()}) == mmr);
            for (Segment *seg = mmr->first(SegmentType::CHORD_REST); seg; seg = seg->next(SegmentType::CHORD_REST)) {
                for (EngravingItem *el : seg->elist()) {
                    if (el && el->is_mm_rest()) {
                        found_mmrest = true;
                        CHECK(el->pool_kind() == EngravingObject::PoolKind::LayoutPool);
                        CHECK(ex_lds->dom_pool().get(RestId{el->dom_id()}) == to_rest(el));
                        CHECK(ex_lds->dom_pool().get(ChordRestId{el->dom_id()}) == to_chord_rest(el));
                    }
                }
            }
        }
    }
    CHECK(found_mmrest);

    // Clearing LayoutDataStore drains all layout-owned DOM objects back to 0 live.
    lds->clear();
    CHECK(lds->dom_pool().total_live() == 0u);
    ex_lds->clear();
    CHECK(ex_lds->dom_pool().total_live() == 0u);
}

TEST("DomPool/ImplicitPlayEventsPreserveEmptyCustomAndCopiedValues") {
    static_assert(sizeof(NoteEvent) == 32);
    const auto xml = single_staff_xml(kQuarterChordMeasure);
    auto opened = g_engine->open(as_bytes(xml));
    REQUIRE(opened);
    auto &master = master_of(**opened);
    auto *note = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0))->up_note();
    REQUIRE(note->play_events().size() == 1u);
    CHECK(note->play_events().front().is_default());
    OwnedPtr<Note> copy(note->clone());
    copy->note_event(0)->set_pitch(3);
    CHECK(copy->play_events().front().pitch() == 3);
    CHECK(note->play_events().front().pitch() == 0);
    note->set_play_events({});
    OwnedPtr<Note> empty(note->clone());
    CHECK(empty->play_events().empty());
    NoteEventList events;
    events.emplace_back(0, 0, 1000, 0.5);
    note->set_play_events(events);
    OwnedPtr<Note> custom(note->clone());
    CHECK(custom->play_events().front().velocity_multiplier() == 0.5);
    events.front().set_velocity_multiplier(1.0);
    note->set_play_events(events);
    CHECK(note->play_events().front().is_default());
}

TEST("DomPool/SourceHandleReuseRejectsStaleAndClearsEidMetadata") {
    const loia::String xml = single_staff_xml(kQuarterChordMeasure);

    auto opened = g_engine->open(as_bytes(xml));
    REQUIRE(opened, "{}", opened.error().message.c_str());
    auto &document = **opened;
    auto &master = master_of(document);
    auto &registry = *master.eid_register();

    // MasterScore itself is tracked via ElementType::SCORE side slot without polluting pooled DOM types.
    const SourceHandle master_handle = master.source_handle();
    REQUIRE(master_handle.valid());
    REQUIRE((static_cast<bool>(master_handle)));
    CHECK(master_handle.document == master.document_id());
    CHECK(master_handle.id.type() == ElementType::SCORE);
    CHECK(registry.item_from_handle(master_handle) == &master);
    CHECK(registry.live_item(master_handle) == &master);

    // Unenrolled AuthoredPool and LayoutPool clones have invalid source_handle() until enrolled.
    Chord *chord = to_chord(master.first_measure()->first(SegmentType::CHORD_REST)->element(0));
    REQUIRE(chord != nullptr);
    Note *note = chord->up_note();
    REQUIRE(note != nullptr);

    {
        OwnedPtr<Note> layout_note(note->clone_layout());
        CHECK(layout_note->pool_kind() == EngravingObject::PoolKind::LayoutPool);
        CHECK(!layout_note->source_handle().valid());
    }

    Note *first = note->clone();
    first->set_ownership_parent(master.dummy());
    REQUIRE(first->pool_kind() == EngravingObject::PoolKind::AuthoredPool);
    CHECK(!first->source_handle().valid());

    const EID first_eid = first->assign_new_eid();
    registry.set_live(*first, true);
    registry.publish(*first, true);

    const SourceHandle first_handle = first->source_handle();
    REQUIRE(first_handle.valid());
    CHECK(first_handle.document == master.document_id());
    CHECK(first_handle.id == first->dom_id());
    CHECK(registry.item_from_handle(first_handle) == first);
    CHECK(registry.live_item(first_handle) == first);
    CHECK(registry.published(first_handle));
    CHECK(registry.item_from_eid(first_eid) == first);

    loia::HashMap<SourceHandle, loia::u32> handle_map;
    handle_map.emplace(first_handle, 7u);
    CHECK(handle_map.find(first_handle)->second == 7u);

    const DomId first_dom_id = first->dom_id();
    delete first;

    // Destroyed object's handle and EID are immediately invalid.
    CHECK(registry.item_from_handle(first_handle) == nullptr);
    CHECK(registry.live_item(first_handle) == nullptr);
    CHECK(!registry.published(first_handle));
    CHECK(registry.item_from_eid(first_eid) == nullptr);

    // Next Note allocation reuses the exact freed pool slot with generation + 1.
    Note *reused = note->clone();
    reused->set_ownership_parent(master.dummy());
    REQUIRE(reused->pool_kind() == EngravingObject::PoolKind::AuthoredPool);
    CHECK(reused->dom_id().slot == first_dom_id.slot);
    CHECK(reused->dom_id().type() == first_dom_id.type());
    CHECK(reused->dom_id().generation() == first_dom_id.generation() + 1u);

    // Reused slot must inherit ZERO stale EID / live / published metadata before or after enroll.
    CHECK(!reused->source_handle().valid());
    CHECK(!reused->eid().is_valid());
    CHECK(registry.item_from_handle(first_handle) == nullptr);

    const SourceHandle reused_handle = registry.enroll(*reused);
    REQUIRE(reused_handle.valid());
    CHECK(reused_handle != first_handle);
    CHECK(reused_handle.id == reused->dom_id());
    CHECK(reused->source_handle() == reused_handle);
    CHECK(!reused->eid().is_valid());
    CHECK(registry.live_item(reused_handle) == nullptr);
    CHECK(!registry.published(reused_handle));
    CHECK(registry.item_from_handle(reused_handle) == reused);
    CHECK(registry.item_from_handle(first_handle) == nullptr);

    delete reused;
    CHECK(registry.item_from_handle(reused_handle) == nullptr);
}

TEST("DomPool/LinkGroupPoolCreateAddRemoveMergeMainElementAndZeroLeaks") {
    const loia::String xml = single_staff_xml(
        R"(<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig><Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></Measure>)"
        R"(<Measure><voice><Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></Measure>)");

    auto opened = g_engine->open(as_bytes(xml));
    REQUIRE(opened, "{}", opened.error().message.c_str());
    auto &document = **opened;
    auto &master = master_of(document);
    LinkGroupPool *pool = master.link_pool();
    REQUIRE(pool != nullptr);

    const auto outline = document.outline();
    REQUIRE(outline);
    REQUIRE(document.edit({loia::Vec<engrave::Op>::of(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(outline->parts.front().id)})}));
    REQUIRE(master.excerpts().size() == 1u);
    Score *excerpt = master.excerpts().front()->excerpt_score();
    REQUIRE(excerpt != nullptr);
    CHECK(excerpt->link_pool() == pool);

    const loia::u32 baseline_groups = pool->live_group_count();
    CHECK(baseline_groups > 0u);

    // Create two independent link groups, verify group-id reuse, merge, unlink, and copy non-aliasing.
    Measure *m1 = master.first_measure();
    Measure *m2 = m1->next_measure();
    Measure *ex_m1 = excerpt->first_measure();
    REQUIRE((m1 && m2 && ex_m1));

    StaffText *a = Factory::create_staff_text(m1->first(SegmentType::CHORD_REST));
    StaffText *b = Factory::create_staff_text(ex_m1->first(SegmentType::CHORD_REST));
    StaffText *c = Factory::create_staff_text(m2->first(SegmentType::CHORD_REST));
    StaffText *d = Factory::create_staff_text(ex_m1->first(SegmentType::CHORD_REST));
    for (StaffText *t : {a, b, c, d}) t->set_track(0);

    // Group 1: link master (a) onto excerpt (b) -> master still wins main_element().
    a->link_to(b);
    const loia::u32 gid1 = a->link_group_id();
    CHECK(gid1 != 0u);
    CHECK(b->link_group_id() == gid1);
    CHECK(pool->live_group_count() == baseline_groups + 1u);
    CHECK(a->is_linked(b));
    CHECK(!a->is_linked()); // a is main_element -> is_linked(nullptr) is false
    CHECK(b->is_linked());  // b is non-main -> is_linked(nullptr) is true
    CHECK(a->main_linked_element() == a);
    CHECK(b->main_linked_element() == a);

    // Copy constructor must never alias the source's link_group_id_.
    OwnedPtr<StaffText> unlinked_copy(a->clone());
    CHECK(unlinked_copy->link_group_id() == 0u);
    CHECK(!unlinked_copy->has_links());
    CHECK(!unlinked_copy->is_linked(a));

    // Group 2: c <-> d, then merge Group 2 into Group 1.
    d->link_to(c);
    const loia::u32 gid2 = c->link_group_id();
    CHECK(gid2 != 0u);
    CHECK(gid2 != gid1);
    CHECK(pool->live_group_count() == baseline_groups + 2u);

    const loia::u32 merged = pool->merge_groups(gid1, gid2);
    CHECK(merged == gid1);
    CHECK(pool->live_group_count() == baseline_groups + 1u);
    CHECK(a->link_count() == 4u);
    for (StaffText *t : {a, b, c, d}) CHECK(t->link_group_id() == gid1);

    // Safe iteration while unlinking every peer collapses the group cleanly when <= 1 remains.
    for (EngravingObject *peer : a->link_list_for_edit()) {
        if (peer != a) peer->unlink();
    }
    CHECK(a->link_group_id() == 0u);
    CHECK(!a->has_links());
    CHECK(pool->live_group_count() == baseline_groups);

    // Next created group reuses a freed slot id.
    b->link_to(a);
    const loia::u32 reused_gid = a->link_group_id();
    CHECK((reused_gid == gid1 || reused_gid == gid2));
    CHECK(pool->live_group_count() == baseline_groups + 1u);

    // Deleting one member of a 2-member group frees the group and clears the survivor.
    delete b;
    CHECK(a->link_group_id() == 0u);
    CHECK(!a->has_links());
    CHECK(pool->live_group_count() == baseline_groups);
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
    master.mut_style().set(Sid::CREATE_MULTI_MEASURE_RESTS, true);
    t_first->link_to(t_mmr);
    CHECK(t_mmr->main_linked_element() == t_first);
    t_first->unlink();

    // MMRest vs subsequent measure at the same item tick (rtick = m1->ticks() on mmr_measure):
    // MMRest wins when CREATE_MULTI_MEASURE_RESTS is enabled, loses when disabled.
    Segment *s_mmr_m2 = mmr_measure->ensure_segment_r(SegmentType::CHORD_REST, m1->ticks());
    StaffText *t_mmr_m2 = Factory::create_staff_text(s_mmr_m2);
    t_mmr_m2->set_track(0);
    t_mmr_m2->link_to(t_second);
    CHECK(t_second->main_linked_element() == t_mmr_m2);
    master.mut_style().set(Sid::CREATE_MULTI_MEASURE_RESTS, false);
    CHECK(t_second->main_linked_element() == t_second);
    t_mmr_m2->unlink();

    delete t_first;
    delete t_second;
    delete t_mmr;
    delete t_mmr_m2;
    m1->mutldata()->mm_rest = nullptr;
    delete mmr_measure;
    CHECK(pool->live_group_count() == baseline_groups);

    // Leaving scope destroys Document / MasterScore, exercising ~LinkGroupPool() live_group_count_ == 0 assertion.
}

TEST("DomPool/LayoutPoolBitSeparationAndScoreResolveCrossPool") {
    const DomId authored_slot1 = DomId::make(1u, 1u, ElementType::NOTE, false);
    const DomId layout_slot1 = DomId::make(1u, 1u, ElementType::NOTE, true);
    CHECK(!authored_slot1.is_null());
    CHECK(!layout_slot1.is_null());
    CHECK(!authored_slot1.is_layout_pool());
    CHECK(layout_slot1.is_layout_pool());
    CHECK(authored_slot1.index() == 0u);
    CHECK(layout_slot1.index() == 0u);
    CHECK(authored_slot1 != layout_slot1);
    CHECK(authored_slot1.slot != layout_slot1.slot);

    const loia::String xml = single_staff_xml(kTwoQuarterChordsMeasure);

    auto opened = g_engine->open(as_bytes(xml));
    REQUIRE(opened, "{}", opened.error().message.c_str());
    auto &document = **opened;
    auto &master = master_of(document);
    auto *lds = master.layout_data_store();
    REQUIRE(lds != nullptr);

    Segment *seg = master.first_measure()->first(SegmentType::CHORD_REST);
    REQUIRE(seg != nullptr);
    Chord *authored_chord = to_chord(seg->element(0));
    REQUIRE(authored_chord != nullptr);
    Note *authored_note = authored_chord->up_note();
    REQUIRE(authored_note != nullptr);

    // First Note in AuthoredPool and first Note in LayoutPool both occupy slot index 0,
    // separated solely by DomId::layout_pool_bit.
    OwnedPtr<Note> layout_note(authored_note->clone_layout());
    REQUIRE(layout_note.get() != nullptr);
    CHECK(!authored_note->dom_id().is_layout_pool());
    CHECK(layout_note->dom_id().is_layout_pool());
    CHECK(authored_note->dom_id().index() == 0u);
    CHECK(layout_note->dom_id().index() == 0u);
    CHECK(authored_note->dom_id() != layout_note->dom_id());

    const NoteId authored_id = EngravingObject::dom_handle(authored_note);
    const NoteId layout_id = EngravingObject::dom_handle(layout_note.get());
    CHECK(master.resolve(authored_id) == authored_note);
    CHECK(master.resolve(layout_id) == layout_note.get());
    CHECK(master.dom_pool()->get(layout_id) == nullptr);
    CHECK(lds->dom_pool().get(authored_id) == nullptr);
    CHECK(master.resolve(ItemId{authored_id}) == authored_note);
    CHECK(master.resolve(ItemId{layout_id}) == layout_note.get());

    // A LayoutPool spanner can reference BOTH an AuthoredPool endpoint and a LayoutPool endpoint
    // on the same Score without slot aliasing.
    OwnedPtr<Slur> layout_slur([&] {
        ScopedLayoutAllocation layout_alloc(&master);
        return Factory::create_slur(master.dummy());
    }());
    REQUIRE(layout_slur->dom_id().is_layout_pool());
    layout_slur->set_start_element(authored_note);
    layout_slur->set_end_element(layout_note.get());
    CHECK(layout_slur->start_element() == authored_note);
    CHECK(layout_slur->end_element() == layout_note.get());

    layout_note.reset();
    CHECK(master.resolve(layout_id) == nullptr);
    CHECK(layout_slur->end_element() == nullptr);
    CHECK(layout_slur->start_element() == authored_note);
}

TEST("DomPool/CrossRefHandlesGenerationalSafetyOnDestroyedEndpoints") {
    const loia::String xml = single_staff_xml(
        loia::String(kTwoQuarterChordsMeasure) +
        R"(<Measure><voice><Chord><durationType>whole</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord></voice></Measure>)");

    auto opened = g_engine->open(as_bytes(xml));
    REQUIRE(opened, "{}", opened.error().message.c_str());
    auto &master = master_of(**opened);

    Measure *m1 = master.first_measure();
    Measure *m2 = m1 ? m1->next_measure() : nullptr;
    REQUIRE((m1 && m2));
    Segment *seg1 = m1->first(SegmentType::CHORD_REST);
    Segment *seg2 = seg1 ? seg1->next(SegmentType::CHORD_REST) : nullptr;
    REQUIRE((seg1 && seg2));
    Chord *c1 = to_chord(seg1->element(0));
    Chord *c2 = to_chord(seg2->element(0));
    REQUIRE((c1 && c2));
    Note *n1 = c1->up_note();
    Note *n2 = c2->up_note();
    REQUIRE((n1 && n2));

    // 1. Spanner / Tie / Glissando endpoints reject destroyed targets even after pool slot reuse.
    {
        Note *ephemeral_start = n1->clone();
        ephemeral_start->set_ownership_parent(master.dummy());
        const DomId old_start_id = ephemeral_start->dom_id();

        OwnedPtr<Slur> slur(Factory::create_slur(master.dummy()));
        slur->set_start_element(ephemeral_start);
        slur->set_end_element(n2);
        REQUIRE(slur->start_element() == ephemeral_start);

        delete ephemeral_start;
        CHECK(slur->start_element() == nullptr);
        CHECK(slur->end_element() == n2);

        OwnedPtr<Note> recycled(n1->clone());
        recycled->set_ownership_parent(master.dummy());
        CHECK(recycled->dom_id().index() == old_start_id.index());
        CHECK(recycled->dom_id().generation() == old_start_id.generation() + 1u);
        CHECK(slur->start_element() == nullptr);

        Tie *tie = Factory::create_tie(master.dummy());
        tie->set_start_element(n1);
        tie->set_end_element(n2);
        n1->set_tie_for(tie);
        n2->set_tie_back(tie);
        delete tie;
        CHECK(n1->tie_for() == nullptr);
        CHECK(n2->tie_back() == nullptr);

        Glissando *gliss = Factory::create_glissando(master.dummy());
        n1->add_spanner_for(gliss);
        n2->add_spanner_back(gliss);
        delete gliss;
        CHECK(n1->spanner_for().empty());
        CHECK(n2->spanner_back().empty());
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
        REQUIRE(tc1->top_tuplet() == outer.get());

        const DomId old_tc1_id = tc1->dom_id();
        delete tc1;
        REQUIRE(inner->elements().size() == 1u);
        CHECK(inner->elements().front() == tc2);

        OwnedPtr<Chord> recycled_chord(c1->clone());
        recycled_chord->set_ownership_parent(master.dummy());
        CHECK(recycled_chord->dom_id().index() == old_tc1_id.index());
        CHECK(recycled_chord->dom_id().generation() == old_tc1_id.generation() + 1u);
        CHECK(inner->elements().size() == 1u);

        delete inner;
        CHECK(tc2->tuplet() == nullptr);
        CHECK(outer->elements().empty());

        Beam *layout_beam = [&] {
            ScopedLayoutAllocation layout_alloc(&master);
            return Factory::create_beam(&master);
        }();
        REQUIRE(layout_beam->dom_id().is_layout_pool());
        OwnedPtr<Chord> layout_bc(c2->clone_layout());
        layout_bc->set_ownership_parent(master.dummy());
        layout_beam->add(tc2);
        layout_beam->add(layout_bc.get());
        delete tc2;
        REQUIRE(layout_beam->elements().size() == 1u);
        CHECK(layout_beam->elements().front() == layout_bc.get());
        delete layout_beam;
        CHECK(layout_bc->authored_beam() == nullptr);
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
        REQUIRE(dyn->left_hairpin() == left_hp);
        const DomId old_hp_id = left_hp->dom_id();
        master.remove_spanner(left_hp);
        delete left_hp;
        CHECK(dyn->left_hairpin() == nullptr);

        OwnedPtr<Hairpin> recycled_hp(Factory::create_hairpin(master.dummy()));
        CHECK(recycled_hp->dom_id().index() == old_hp_id.index());
        CHECK(recycled_hp->dom_id().generation() == old_hp_id.generation() + 1u);
        CHECK(dyn->left_hairpin() == nullptr);

        Measure *ephemeral_m = Factory::create_measure(&master);
        ephemeral_m->set_tick(m2->end_tick());
        const DomId old_m_id = ephemeral_m->dom_id();
        RangeLock lock(m2, ephemeral_m);
        master.add_system_lock(lock);
        REQUIRE(master.system_locks()->all_locks().size() == 1u);

        delete ephemeral_m;
        CHECK(lock.end_mb() == nullptr);
        CHECK(master.system_locks()->all_locks().empty());

        OwnedPtr<Measure> recycled_m(Factory::create_measure(&master));
        CHECK(recycled_m->dom_id().index() == old_m_id.index());
        CHECK(recycled_m->dom_id().generation() == old_m_id.generation() + 1u);
        CHECK(lock.end_mb() == nullptr);
        master.clear_system_locks();
    }
}

TEST("DomPool/ScoreHandlesMStaffMoveLayoutDualModeAndCompositeTeardown") {
    static_assert(std::random_access_iterator<DomHandleRange<EngravingItem>::Iterator>);

    const loia::String xml = single_staff_xml(kQuarterChordMeasure);
    auto opened = g_engine->open(as_bytes(xml));
    REQUIRE(opened, "{}", opened.error().message.c_str());
    auto &master = master_of(**opened);
    DomPoolStore *authored = master.dom_pool();
    REQUIRE(authored != nullptr);

    // 1. Score DomId registration for MasterScore and Excerpt Score, plus generation bump on teardown.
    const ScoreId master_id = EngravingObject::dom_handle<Score>(&master);
    REQUIRE(!master_id.is_null());
    CHECK(master_id.type() == ElementType::SCORE);
    CHECK(master.resolve(master_id) == &master);
    CHECK(master.resolve(MasterScoreId{master_id.id}) == &master);
    CHECK(master.resolve(ObjectId{master_id.id}) == &master);

    ScoreId ex1_id;
    {
        auto owner = master.create_score();
        Score *excerpt1 = owner.get();
        ex1_id = EngravingObject::dom_handle<Score>(excerpt1);
        REQUIRE(!ex1_id.is_null());
        CHECK(ex1_id != master_id);
        CHECK(master.resolve(ex1_id) == excerpt1);
        CHECK(excerpt1->resolve(master_id) == &master);
        CHECK(excerpt1->resolve(MasterScoreId{ex1_id.id}) == nullptr);
        CHECK(excerpt1->dummy()->ownership_parent() == excerpt1);
    }
    CHECK(master.resolve(ex1_id) == nullptr);

    {
        auto owner = master.create_score();
        Score *excerpt2 = owner.get();
        const ScoreId ex2_id = EngravingObject::dom_handle<Score>(excerpt2);
        CHECK(ex2_id.index() == ex1_id.index());
        CHECK(ex2_id.generation() == ex1_id.generation() + 1u);
        CHECK(master.resolve(ex2_id) == excerpt2);
        CHECK(master.resolve(ex1_id) == nullptr);
    }

    // 2. MStaff value-move construction, move-assignment, and teardown via handles with zero pool leaks.
    Measure *m1 = master.first_measure();
    REQUIRE(m1 != nullptr);
    const loia::u64 live_before_mstaff = authored->total_live();
    {
        MeasureNumber *mn = Factory::create_measure_number(m1);
        MMRestRange *mmr = Factory::create_mm_rest_range(m1);
        Spacer *sp_up = Factory::create_spacer(m1);
        Spacer *sp_dn = Factory::create_spacer(m1);
        CHECK(authored->total_live() == live_before_mstaff + 4u);

        MStaff ms1(&master);
        ms1.set_measure_number(mn);
        ms1.set_mm_range_text(mmr);
        ms1.set_vspacer_up(sp_up);
        ms1.set_vspacer_down(sp_dn);

        MStaff ms2(loia::move(ms1));
        CHECK(ms1.measure_number() == nullptr);
        CHECK(ms1.vspacer_up() == nullptr);
        CHECK(ms2.measure_number() == mn);
        CHECK(ms2.mm_range_text() == mmr);
        CHECK(ms2.vspacer_up() == sp_up);
        CHECK(ms2.vspacer_down() == sp_dn);

        MStaff ms3(&master);
        Spacer *replaced_up = Factory::create_spacer(m1);
        const SpacerId replaced_id = EngravingObject::dom_handle(replaced_up);
        ms3.set_vspacer_up(replaced_up);
        ms3 = loia::move(ms2);
        CHECK(master.resolve(replaced_id) == nullptr);
        CHECK(authored->total_live() == live_before_mstaff + 4u);
        CHECK(ms3.measure_number() == mn);
        CHECK(ms3.vspacer_down() == sp_dn);
    }
    CHECK(authored->total_live() == live_before_mstaff);

    // 3. Dual-mode LayoutPool handles on EngravingItem::left_paren and Lyrics::separator.
    {
        auto *lds = master.layout_data_store();
        REQUIRE(lds != nullptr);
        const loia::u64 layout_live_before = lds->dom_pool().total_live();
        const loia::u64 authored_live_before = authored->total_live();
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
                REQUIRE(lp->dom_id().is_layout_pool());
                rest->add(lp);
                layout_paren_id = EngravingObject::dom_handle(lp);

                LyricsLine *sep = Factory::create_lyrics_line(lyr.get());
                REQUIRE(sep->dom_id().is_layout_pool());
                lyr->add(sep);
                layout_sep_id = EngravingObject::dom_handle(sep);
            }
            CHECK(rest->left_paren() == master.resolve(layout_paren_id));
            CHECK(lyr->separator() == master.resolve(layout_sep_id));
            CHECK(lds->dom_pool().total_live() == layout_live_before + 2u);
        }
        CHECK(authored->total_live() == authored_live_before);
        CHECK(lds->dom_pool().total_live() == layout_live_before);
    }

    // 4. Composite Chord tree teardown, zero-copy DomHandleRange backing, and slot generation bump.
    const loia::u64 live_before_chord = authored->total_live();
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

        CHECK(chord->notes().handles().data() == chord->note_ids().data());
        CHECK(chord->grace_notes().handles().data() == chord->grace_note_ids().data());
        CHECK(chord->articulations().handles().data() == chord->articulation_ids().data());
        CHECK(chord->lyrics().handles().data() == chord->lyrics_ids().data());
        CHECK(chord->arpeggio() == arp);
        CHECK(note->accidental() == acc);
        CHECK(note->left_paren() == lp);
    }
    CHECK(authored->total_live() == live_before_chord);
    CHECK(master.resolve(note_id) == nullptr);
    CHECK(master.resolve(grace_id) == nullptr);
    CHECK(master.resolve(arp_id) == nullptr);
    CHECK(master.resolve(acc_id) == nullptr);
    CHECK(master.resolve(lp_id) == nullptr);

    {
        OwnedPtr<Arpeggio> reused_arp(Factory::create_arpeggio(master.dummy()));
        CHECK(reused_arp->dom_id().index() == arp_id.index());
        CHECK(reused_arp->dom_id().generation() == arp_id.generation() + 1u);
        CHECK(master.resolve(arp_id) == nullptr);
    }
    CHECK(authored->total_live() == live_before_chord);
}

TEST("TransactionJournal/RepeatedPitchWritesPreserveMembership") {
    auto opened = g_engine->open(write470_fixture());
    REQUIRE(opened);
    auto &master = master_of(**opened);
    OwnedPtr<Chord> chord(Factory::create_chord(master.dummy()));
    chord->set_track(0);
    auto *a = Factory::create_note(chord.get());
    auto *b = Factory::create_note(chord.get());
    a->set_pitch(60, 14, 16);
    b->set_pitch(62, 16, 18);
    chord->add(a);
    chord->add(b);
    const auto count = master.dom_pool()->total_live();
    master.begin_transaction();
    a->set_pitch(61, 21, 23);
    b->set_pitch(65, 13, 15);
    const auto cells = master.mutation_session()->journal.stats.cells;
    a->set_pitch(64, 18, 20);
    CHECK(master.mutation_session()->journal.stats.cells == cells);
    master.finish_transaction(false);
    CHECK(a->pitch() == 60);
    CHECK(a->tpc1() == 14);
    CHECK(a->tpc2() == 16);
    CHECK(b->pitch() == 62);
    CHECK(b->tpc1() == 16);
    CHECK(b->tpc2() == 18);
    CHECK(master.dom_pool()->total_live() == count);
}

TEST("TransactionJournal/HoleAppendGrowthAndSaturatedLane") {
    TransactionJournal journal;
    TransactionJournal *active = nullptr;
    TypedDomPool<PoolItem, 8> pool(ElementType::NOTE);
    pool.bind_recorder(&active);
    loia::Vec<DomId> ids;
    for (unsigned i = 0; i < 7; ++i) ids.push_back(pool.emplace(i).first);
    pool.destroy(pool.get(ids[2]), 2);
    journal.begin();
    active = &journal;
    auto [transient, item] = pool.emplace(42);
    REQUIRE(transient.index() == 2u);
    pool.destroy(item, transient.index());
    loia::Vec<DomId> provisional;
    for (unsigned i : {2u, 7u, 8u}) {
        provisional.push_back(pool.emplace(i).first);
        CHECK(provisional.back().index() == i);
    }
    pool.destroy(pool.get(ids[1]), 1);
    const auto reused = pool.emplace(91).first;
    CHECK(reused.index() == 1u);
    REQUIRE(pool.chunk_count() == 2u);
    active = nullptr;
    journal.abort();
    REQUIRE(pool.chunk_count() == 1u);
    CHECK(pool.live_count() == 6u);
    REQUIRE(pool.get(ids[1]));
    CHECK(pool.get(ids[1])->value == 1u);
    CHECK(!pool.get(reused));
    for (auto old : provisional) {
        const auto current = pool.emplace(33).first;
        CHECK(current.index() == old.index());
        CHECK(current.generation() > old.generation());
        CHECK(!pool.get(old));
    }
    CHECK(!pool.get(transient));
    pool.set_generation_for_test(1, DomId::max_generation - 1);
    const auto original = DomId::make(2u, DomId::max_generation - 1, ElementType::NOTE);
    journal.begin();
    active = &journal;
    pool.destroy(pool.get(original), 1);
    const auto last = pool.emplace(99).first;
    CHECK(last.generation() == DomId::max_generation);
    active = nullptr;
    journal.abort();
    REQUIRE(pool.get(original));
    pool.destroy(pool.get(original), 1);
    CHECK(pool.emplace(100).first.index() != 1u);
    CHECK(!pool.get(last));
    loia::Vec<DomId> remaining;
    pool.for_each_live([&](DomId id, PoolItem &) { remaining.push_back(id); });
    for (auto id : remaining) pool.destroy(pool.get(id), id.index());
}

TEST("TransactionJournal/ScoreAndSideFloorsSurviveTruncationAndReuse") {
    const auto xml = single_staff_xml(kQuarterChordMeasure);
    auto opened = g_engine->open(as_bytes(xml));
    REQUIRE(opened);
    auto &master = master_of(**opened);
    DomPoolStore store;
    ScoreSlotTable table;
    table.store = &store;
    EIDRegister registry(&store);
    TransactionJournal journal;
    for (unsigned round = 0; round < 3; ++round) {
        journal.begin();
        store.recorder = &journal;
        const auto score = table.register_score(&master);
        const auto side = registry.enroll(master);
        REQUIRE(registry.item_from_handle(side) == &master);
        store.recorder = nullptr;
        journal.abort();
        CHECK(!table.get(score));
        CHECK(!registry.item_from_handle(side));
        const auto next = table.register_score(&master);
        const auto current = registry.enroll(master);
        CHECK(score.index() == next.index());
        CHECK(side.id.index() == current.id.index());
        CHECK(score.generation() < next.generation());
        CHECK(side.id.generation() < current.id.generation());
        CHECK(!table.get(score));
        CHECK(!registry.item_from_handle(side));
        table.unregister_score(next);
        registry.reset_slot(current.id);
    }
    const auto live_score = table.register_score(&master);
    const auto live_side = registry.enroll(master);
    journal.begin();
    store.recorder = &journal;
    table.unregister_score(live_score);
    registry.reset_slot(live_side.id);
    const auto provisional_score = table.register_score(&master);
    const auto provisional_side = registry.enroll(master);
    store.recorder = nullptr;
    journal.abort();
    CHECK(table.get(live_score) == &master);
    CHECK(registry.item_from_handle(live_side) == &master);
    CHECK(!table.get(provisional_score));
    CHECK(!registry.item_from_handle(provisional_side));
    table.unregister_score(live_score);
    registry.reset_slot(live_side.id);

    const bool previous = loia::exchange(MScore::deterministic_ids, true);
    journal.begin();
    store.recorder = &journal;
    const auto provisional = registry.new_eid();
    store.recorder = nullptr;
    journal.abort();
    const auto next = registry.new_eid();
    MScore::deterministic_ids = previous;
    CHECK(next.first() > provisional.first());
    loia::u64 exhausted = loia::max_value<loia::u64>() - 1;
    CHECK_DEATH(loia::ignore = EID::new_unique_sequential(exhausted), "sequential EID space exhausted");
}

#ifndef NDEBUG
TEST("TransactionJournal/MissingAndLateBeforeImagesAreDetectedEvenForEqualWrites") {
    TransactionJournal tx;
    int value = 3;
    const CellKey key{TxTable::HEADER, &value};
    tx.begin();
    tx.observe_write(key);
    value = 3;
    CHECK(!tx.covered());
    tx.field(value);
    CHECK(!tx.covered());
    tx.stamps.clear();
    tx.writes_by_table = {};
    tx.abort();
    tx.begin();
    tx.field(value);
    value = 7;
    tx.field(value);
    value = 3;
    CHECK(tx.covered());
    CHECK(tx.stamps[key].writes == 2u);
    // A storage write outside the observed key set must invalidate the run.
    auto &counter = tx.writes_by_table[static_cast<loia::usize>(key.table)];
    ++counter;
    CHECK(!tx.covered());
    --counter;
    loia::Vec<int> order;
    tx.before_splice([&order]() -> auto & { return order; }, 0, 0, 1);
    order.push_back(1);
    ++tx.splice_writes;
    CHECK(!tx.covered());
    --tx.splice_writes;
    CHECK(tx.stats.cells == 1u);
    tx.abort();
    CHECK(value == 3);
}
#endif

TEST("DomPool/RollbackDoesNotReissueProvisionalOrSaturatedHandles") {
    TypedDomPool<PoolItem, 8> pool(ElementType::NOTE);
    auto [original, ptr] = pool.emplace(1u, 1u);
    TransactionJournal journal;
    TransactionJournal *active = &journal;
    pool.bind_recorder(&active);
    journal.begin();
    pool.destroy(ptr, original.index());
    auto provisional = pool.emplace(2u, 2u).first;
    REQUIRE(provisional.index() == original.index());
    active = nullptr;
    journal.abort();
    REQUIRE(pool.get(original));
    CHECK(!pool.get(provisional));
    pool.destroy(pool.get(original), original.index());
    auto [replacement, next] = pool.emplace(3u, 3u);
    CHECK(replacement.index() == provisional.index());
    CHECK(replacement.generation() > provisional.generation());
    CHECK(!pool.get(provisional));
    pool.set_generation_for_test(replacement.index(), DomId::max_generation);
    const auto saturated = DomId::make(1u, DomId::max_generation, ElementType::NOTE);
    REQUIRE(pool.get(saturated) == next);
    pool.destroy(next, replacement.index());
    REQUIRE(pool.release_all_chunks());
    auto [fresh, last] = pool.emplace(4u, 4u);
    CHECK(!pool.get(saturated));
    CHECK(fresh.index() != saturated.index());
    pool.destroy(last, fresh.index());
}

TEST("DomPool/ReleaseAllChunksPreservesMonotonicGenerations") {
    // 1. Direct TypedDomPool: generations continue monotonically across release_all_chunks().
    {
        TypedDomPool<PoolItem, 8> pool(ElementType::NOTE);
        const auto [id_a, ptr_a] = pool.emplace(1u, 1u);
        CHECK(id_a.index() == 0u);
        CHECK(id_a.generation() == 1u);
        pool.destroy(ptr_a, id_a.index());

        const auto [id_b, ptr_b] = pool.emplace(2u, 2u);
        CHECK(id_b.index() == 0u);
        CHECK(id_b.generation() == 2u);
        pool.destroy(ptr_b, id_b.index());

        REQUIRE(pool.release_all_chunks());
        CHECK(pool.chunk_count() == 0u);

        const auto [id_c, ptr_c] = pool.emplace(3u, 3u);
        CHECK(id_c.index() == 0u);
        CHECK(id_c.generation() > id_b.generation());
        CHECK(pool.get(id_a) == nullptr);
        CHECK(pool.get(id_b) == nullptr);
        CHECK(pool.get(id_c) == ptr_c);

        pool.destroy(ptr_c, id_c.index());
        CHECK(pool.release_all_chunks());
    }

    // 2. Score LayoutDataStore::clear(): handles captured before clear remain invalid after re-layout.
    const loia::String xml = single_staff_xml(kQuarterChordMeasure);

    auto opened = g_engine->open(as_bytes(xml));
    REQUIRE(opened, "{}", opened.error().message.c_str());
    auto &document = **opened;
    auto &master = master_of(document);

    REQUIRE(document.render({.format = engrave::RenderFormat::SVG}));
    auto *lds = master.layout_data_store();
    REQUIRE(lds != nullptr);
    REQUIRE(!master.pages().empty());
    REQUIRE(!master.systems().empty());

    const DomHandle<Page> old_page_id{master.pages().front()->dom_id()};
    const DomHandle<System> old_sys_id{master.systems().front()->dom_id()};
    REQUIRE(master.resolve(old_page_id) == master.pages().front());
    REQUIRE(master.resolve(old_sys_id) == master.systems().front());

    lds->clear();
    CHECK(lds->dom_pool().total_live() == 0u);
    CHECK(master.resolve(old_page_id) == nullptr);
    CHECK(master.resolve(old_sys_id) == nullptr);

    REQUIRE(document.render({.format = engrave::RenderFormat::SVG}));
    REQUIRE(!master.pages().empty());
    REQUIRE(!master.systems().empty());
    const DomHandle<Page> new_page_id{master.pages().front()->dom_id()};
    const DomHandle<System> new_sys_id{master.systems().front()->dom_id()};
    CHECK(new_page_id.index() == old_page_id.index());
    CHECK(new_sys_id.index() == old_sys_id.index());
    CHECK(new_page_id.generation() > old_page_id.generation());
    CHECK(new_sys_id.generation() > old_sys_id.generation());
    CHECK(master.resolve(old_page_id) == nullptr);
    CHECK(master.resolve(old_sys_id) == nullptr);
    CHECK(lds->dom_pool().get(old_page_id) == nullptr);
    CHECK(lds->dom_pool().get(old_sys_id) == nullptr);
    CHECK(master.resolve(new_page_id) == master.pages().front());
    CHECK(master.resolve(new_sys_id) == master.systems().front());
}

TEST("DomPool/ParentRemainsResolvableDuringTeardownForMeasureRangeInvalidation") {
    const loia::String xml = single_staff_xml(
        R"(<Measure><LayoutBreak><subtype>line</subtype></LayoutBreak><voice>)"
        R"(<TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>)"
        R"(<Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>)"
        R"(<Rest><durationType>half</durationType></Rest><Rest><durationType>quarter</durationType></Rest></voice></Measure>)"
        R"(<Measure><voice><Chord><durationType>quarter</durationType><Note><pitch>64</pitch><tpc>18</tpc></Note></Chord>)"
        R"(<Rest><durationType>half</durationType></Rest><Rest><durationType>quarter</durationType></Rest></voice></Measure>)");

    auto opened = g_engine->open(as_bytes(xml));
    REQUIRE(opened, "{}", opened.error().message.c_str());
    auto &document = **opened;
    auto &master = master_of(document);
    REQUIRE(document.render({.format = engrave::RenderFormat::SVG}));

    Measure *m1 = master.first_measure();
    Measure *m2 = m1 ? m1->next_measure() : nullptr;
    REQUIRE((m1 && m2));
    Segment *seg1 = m1->first(SegmentType::CHORD_REST);
    Segment *seg2 = m2->first(SegmentType::CHORD_REST);
    REQUIRE((seg1 && seg2));
    Chord *c1 = to_chord(seg1->element(0));
    Chord *c2 = to_chord(seg2->element(0));
    REQUIRE((c1 && c2));
    REQUIRE(c2->has_layout_data());
    REQUIRE(c2->ldata()->is_set_shape());
    REQUIRE(!seg2->staff_shape(0).empty());

    // Detach c1 from seg1's slot without reparenting to dummy, then delete c1 directly.
    // While ~Chord() destroys its Note, c1 must remain resolvable so Note's LayoutDataStore::erase
    // resolves enclosing_measure_by_ownership() == m1 instead of falling back to whole-score invalidation.
    seg1->set_element(0, nullptr);
    REQUIRE(c1->ownership_parent() == seg1);
    delete c1;

    CHECK(c2->ldata()->is_set_shape());
    CHECK(!seg2->staff_shape(0).empty());
}

TEST("DomPool/RestoreMmRestSourcesMovesAllDisplayMeasureItems") {
    const loia::String xml = single_staff_xml(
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
    REQUIRE(opened, "{}", opened.error().message.c_str());
    auto &master = master_of(**opened);

    Measure *first = master.first_measure();
    Measure *last = first ? first->next_measure() : nullptr;
    REQUIRE((first && last));
    CHECK(first->mm_rest() == nullptr);

    int first_segno = 0;
    for (EngravingItem *item : first->el()) {
        if (item->is_marker() && to_marker(item)->marker_type() == MarkerType::SEGNO) ++first_segno;
    }
    CHECK(first->el().size() == 1u);
    CHECK(first_segno == 1);

    int last_fine = 0;
    int last_jump = 0;
    int last_break = 0;
    for (EngravingItem *item : last->el()) {
        if (item->is_marker() && to_marker(item)->marker_type() == MarkerType::FINE) ++last_fine;
        if (item->is_jump()) ++last_jump;
        if (item->is_layout_break() && to_layout_break(item)->layout_break_type() == LayoutBreakType::LINE) ++last_break;
    }
    CHECK(last->el().size() == 3u);
    CHECK(last_fine == 1);
    CHECK(last_jump == 1);
    CHECK(last_break == 1);
}

TEST("DomPool/StaveSharingDisplayLyricsUseLayoutPoolSeparators") {
    constexpr loia::StrView xml = R"(<?xml version="1.0" encoding="UTF-8"?>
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
    REQUIRE(opened, "{}", opened.error().message.c_str());
    auto &document = **opened;
    auto &master = master_of(document);
    REQUIRE(document.render({.format = engrave::RenderFormat::SVG}));

    int display_separators = 0;
    int authored_separators = 0;
    for (Measure *m = master.first_measure(); m; m = m->next_measure()) {
        for (Segment &seg : m->segments()) {
            if (!seg.is_chord_rest_type()) continue;
            if (seg.has_layout_data()) {
                for (EngravingItem *copy : seg.ldata()->display_copies) {
                    if (!copy || !copy->is_chord()) continue;
                    for (Lyrics *lyr : to_chord(copy)->lyrics()) {
                        CHECK(lyr->is_layout_owned());
                        CHECK(lyr->separator() == nullptr);
                        if (LyricsLine *sep = lyr->rendered_separator()) {
                            ++display_separators;
                            CHECK(sep->is_layout_owned());
                            CHECK(sep->pool_kind() == EngravingObject::PoolKind::LayoutPool);
                            CHECK(sep->ownership_parent() == lyr);
                        }
                    }
                }
            }
            for (EngravingItem *el : seg.elist()) {
                if (!el || !el->is_chord()) continue;
                for (Lyrics *lyr : to_chord(el)->lyrics()) {
                    CHECK(!lyr->is_layout_owned());
                    CHECK(lyr->separator() == nullptr);
                    if (LyricsLine *sep = lyr->rendered_separator()) {
                        ++authored_separators;
                        CHECK(sep->is_layout_owned());
                        CHECK(sep->pool_kind() == EngravingObject::PoolKind::LayoutPool);
                    }
                }
            }
        }
    }
    CHECK(display_separators >= 2);
    CHECK(authored_separators >= 2);

    auto *lds = master.layout_data_store();
    REQUIRE(lds != nullptr);
    lds->clear();
    CHECK(lds->dom_pool().total_live() == 0u);
}

TEST("DomPool/MeasureAndSegmentViewsPreserveSourceOrderUnderLayoutBarrier") {
    MeasureBaseList empty;
    CHECK(empty.measure_bases_view().empty());
    CHECK(empty.measures_view().reversed().empty());

    const auto xml = single_staff_xml(kQuarterChordMeasure);
    auto opened = g_engine->open(as_bytes(xml));
    REQUIRE(opened);
    auto &master = master_of(**opened);
    auto *first = master.first_measure();
    REQUIRE(first);
    auto *last = Factory::create_measure(&master);
    last->set_tick(first->end_tick());
    auto *vbox = Factory::create_v_box(&master);
    auto *hbox = Factory::create_h_box(&master);
    master.measures()->insert_before(first, vbox);
    master.measures()->append(hbox);
    master.measures()->append(last);

    CHECK(last->segments_view().empty());
    CHECK(last->rendered().first() == nullptr);
    CHECK(last->rendered().reversed().empty());
    CHECK(last->rendered().enabled().empty());
    auto *a = last->get_segment_r(SegmentType::CHORD_REST, Fraction(0, 1));
    auto *middle = last->get_segment_r(SegmentType::CLEF, Fraction(1, 4));
    auto *b = last->get_segment_r(SegmentType::CHORD_REST, Fraction(1, 2));
    REQUIRE((a && middle && b));
    a->set_enabled(false);
    CHECK(last->rendered().enabled().first() == middle);
    CHECK(last->rendered().before(*b).first() == middle);
    CHECK(last->rendered().after(*a, SegmentType::CHORD_REST).first() == b);
    CHECK(last->rendered().find_segment(SegmentType::CLEF, middle->tick()) == middle);
    CHECK(rendered_prev1(*a) == first->rendered().last());

    const Score &score = master;
    const Measure &bar = *last;
    static_assert(loia::is_same_v<decltype(*score.measures_view().begin()), const Measure *>);
    static_assert(loia::is_same_v<decltype(*score.measure_bases_view().begin()), const MeasureBase *>);
    static_assert(loia::is_same_v<decltype(*bar.segments_view().begin()), const Segment *>);
    static_assert(loia::is_same_v<decltype(*last->segments_view().begin()), Segment *>);
    LayoutReadBarrier barrier;
    CHECK(score.measure_bases_view().to_vec() == loia::Vec<const MeasureBase *>::of(vbox, first, hbox, last));
    CHECK(master.measures_view().to_vec() == loia::Vec<Measure *>::of(first, last));
    CHECK(score.measures_view().reversed().to_vec() == loia::Vec<const Measure *>::of(last, first));
    CHECK(score.measures_view().from(hbox->list_index()).first() == last);
    CHECK(first->next_measure() == last);
    CHECK(last->prev_measure() == first);
    CHECK(bar.segments_view().to_vec() == loia::Vec<const Segment *>::of(a, middle, b));
    CHECK(bar.segments_view(SegmentType::CHORD_REST).reversed().to_vec() == loia::Vec<const Segment *>::of(b, a));
    CHECK(bar.segments_view(SegmentType::KEY_SIG | SegmentType::CLEF).first() == middle);
    CHECK(bar.segments_view(SegmentType::TIME_TICK).empty());
    CHECK(bar.segments_enabled_view().first() == a);
    CHECK(bar.segments_enabled_view().last() == b);
}

TEST("DomPool/DoSetScoreSyncsMeasureAndChordCachedScorePointers") {
    const loia::String xml = single_staff_xml(
        R"(<Measure><voice><TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig><Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></Measure>)");

    auto opened = g_engine->open(as_bytes(xml));
    REQUIRE(opened, "{}", opened.error().message.c_str());
    auto &document = **opened;
    auto &master = master_of(document);
    const auto outline = document.outline();
    REQUIRE(outline);
    REQUIRE(document.edit({loia::Vec<engrave::Op>::of(engrave::GenerateExcerpts{loia::Vec<engrave::Ref>::of(outline->parts.front().id)})}));
    REQUIRE(master.excerpts().size() == 1u);
    Score *excerpt = master.excerpts().front()->excerpt_score();
    REQUIRE(excerpt != nullptr);
    REQUIRE(excerpt->dom_pool() == master.dom_pool());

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

    REQUIRE(m->score() == &master);
    REQUIRE(m->mstaves()[0].score() == &master);
    REQUIRE(ch->note_parentheses().front().score() == &master);

    // Reparenting triggers EngravingObject::do_set_score(excerpt) directly (bypassing Measure/Chord::set_score_impl).
    m->set_ownership_parent(excerpt);

    CHECK(m->score() == excerpt);
    CHECK(m->mstaves()[0].score() == excerpt);
    CHECK(m->mstaves()[0].measure_number() == mn);
    CHECK(mn->score() == excerpt);
    CHECK(m->segments().first() == seg);
    CHECK(seg->score() == excerpt);
    CHECK(ch->score() == excerpt);
    REQUIRE(ch->note_parentheses().size() == 1u);
    CHECK(ch->note_parentheses().front().score() == excerpt);
    REQUIRE(ch->note_parentheses().front().notes().size() == 1u);
    CHECK(ch->note_parentheses().front().notes().front() == n);

    m.reset();
}

TEST("DomPool/PoolLookupViewStaysSyncedAcrossGrowthReuseRollbackAndRelease") {
    PoolLookupView view{};
    TypedDomPool<PoolItem, 8> pool(ElementType::NOTE, false);
    pool.bind_lookup_view(&view);

    // Grow across 10 chunks (80 slots) to force multiple chunk_ptrs_ reallocations.
    loia::Vec<loia::Pair<DomId, PoolItem *>> live;
    for (loia::u64 i = 0; i < 80; ++i) {
        auto [id, ptr] = pool.emplace(i * 10u + 1u, i);
        live.push_back({id, ptr});
        CHECK(view.lookup_raw(id) == (static_cast<void *>(ptr)));
        CHECK((view.lookup_raw_fixed<8>(id)) == (static_cast<void *>(ptr)));
    }
    CHECK(view.next_fresh == 80u);

    // Destroy every second item and verify stale-generation rejection via PoolLookupView.
    loia::Vec<DomId> destroyed_ids;
    for (loia::usize i = 0; i < live.size(); i += 2) {
        pool.destroy(live[i].second, live[i].first.index());
        destroyed_ids.push_back(live[i].first);
        CHECK(view.lookup_raw(live[i].first) == nullptr);
        CHECK((view.lookup_raw_fixed<8>(live[i].first)) == nullptr);
    }

    // Roll back growth from 10 chunks with 40 live items.
    TransactionJournal journal;
    TransactionJournal *active = &journal;
    pool.bind_recorder(&active);
    journal.begin();
    loia::Vec<loia::Pair<DomId, PoolItem *>> provisional;
    for (loia::u64 i = 0; i < 90; ++i) {
        auto [id, ptr] = pool.emplace(9000u + i, i);
        provisional.push_back({id, ptr});
        CHECK(view.lookup_raw(id) == (static_cast<void *>(ptr)));
        CHECK((view.lookup_raw_fixed<8>(id)) == (static_cast<void *>(ptr)));
    }
    CHECK(view.next_fresh > 80u);

    active = nullptr;
    journal.abort();
    CHECK(view.next_fresh == 80u);
    for (DomId stale : destroyed_ids) {
        CHECK(view.lookup_raw(stale) == nullptr);
        CHECK((view.lookup_raw_fixed<8>(stale)) == nullptr);
    }
    for (loia::usize i = 1; i < live.size(); i += 2) {
        void *raw = view.lookup_raw(live[i].first);
        REQUIRE(raw != nullptr);
        CHECK(raw == (view.lookup_raw_fixed<8>(live[i].first)));
        CHECK((static_cast<PoolItem *>(raw)->value) == i * 10u + 1u);
    }
    for (const auto &[id, _] : provisional) {
        if (id.index() >= 80u) {
            CHECK(view.lookup_raw(id) == nullptr);
            CHECK((view.lookup_raw_fixed<8>(id)) == nullptr);
        }
    }

    // Destroy remaining live items, release all chunks, verify empty view, then re-allocate.
    for (loia::usize i = 1; i < live.size(); i += 2) {
        pool.destroy(live[i].second, live[i].first.index());
    }
    CHECK(pool.release_all_chunks());
    CHECK(view.next_fresh == 0u);
    CHECK(view.lookup_raw(live[1].first) == nullptr);

    auto [fresh_id, fresh_ptr] = pool.emplace(4242u, 7u);
    CHECK(view.lookup_raw(fresh_id) == (static_cast<void *>(fresh_ptr)));
    CHECK((view.lookup_raw_fixed<8>(fresh_id)) == (static_cast<void *>(fresh_ptr)));
    pool.destroy(fresh_ptr, fresh_id.index());
    CHECK(pool.release_all_chunks());
}

TEST("DomPool/DomPoolStoreInlineViewsRejectSentinelsAndMatchLiveObjects") {
    const loia::String xml = single_staff_xml(kTwoQuarterChordsMeasure);
    auto opened = g_engine->open(as_bytes(xml));
    REQUIRE(opened, "{}", opened.error().message.c_str());
    auto &master = master_of(**opened);
    const DomPoolStore *pool = master.dom_pool();
    REQUIRE(pool != nullptr);

    // Sentinel types have unbound (next_fresh == 0) views and resolve to nullptr.
    CHECK(pool->get_object(DomId::make(1u, 1u, ElementType::INVALID)) == nullptr);
    CHECK(pool->get_object(DomId::make(1u, 1u, ElementType::SCORE)) == nullptr);
    CHECK(pool->get_object(DomId::make(1u, 1u, ElementType::STEM)) == nullptr);

    Measure *m = master.first_measure();
    REQUIRE(m != nullptr);
    CHECK((pool->get_concrete<Measure>(m->dom_id())) == m);
    CHECK(pool->get_object(m->dom_id()) == (static_cast<EngravingObject *>(m)));
    CHECK((pool->view_for<Measure>().lookup_raw_fixed<DomPoolTypeTraits<Measure>::chunk_size>(m->dom_id())) == (static_cast<void *>(m)));

    // Wrong concrete type tag must fail get_concrete<T>.
    CHECK((pool->get_concrete<Note>(m->dom_id())) == nullptr);
    // Layout pool bit mismatch must fail authored pool lookup.
    const DomId layout_fake = DomId::make(m->dom_id().index() + 1u, m->dom_id().generation(), ElementType::MEASURE, true);
    CHECK((pool->get_concrete<Measure>(layout_fake)) == nullptr);
    CHECK(pool->get_object(layout_fake) == nullptr);
}
