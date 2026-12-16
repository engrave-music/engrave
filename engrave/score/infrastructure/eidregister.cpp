module;
#include <loia/macros/assert.h>

module engrave.score.dom:impl_eidregister;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import :fwd;
import :infra_id;
import :infra_geom;
import :infra_pool;
import :infra_style;
import :infra_rhythm;
import :infra_harmony;
import :infra_staff;
import :object;
import :item_bases;
import :measure;
import :chord_note;
import :text;
import :staff;
import :parts;
import :page_layout;
import :score;

/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

using namespace engrave::score;

namespace {
loia::Atomic<loia::u64> next_document{1};
} // namespace

EIDRegister::EIDRegister(DomPoolStore *dom_pool) : dom_pool_(dom_pool) {
    // Exhaustion is permanent: never wrap an incarnation and revive an old handle.
    auto current = next_document.load(loia::MemoryOrder::Relaxed);
    do {
        if (current == loia::max_value<loia::u64>()) loia::panic("document handle space exhausted");
    } while (!next_document.compare_exchange_weak(current, current + 1, loia::MemoryOrder::Relaxed));
    document_ = current;
    side_slots_.emplace_back(); // slot zero is invalid
}

void EIDRegister::before_header() {
    if (auto *tx = recorder()) {
        tx->field(repairs_, TxTable::EID_HEADER);
        tx->field(membership_ready_, TxTable::EID_HEADER);
        tx->field(non_score_side_count_, TxTable::EID_HEADER);
        tx->field(free_side_slot_, TxTable::EID_HEADER);
    }
}

void EIDRegister::before_reverse(EID eid) {
    if (auto *tx = recorder(); tx && eid.is_valid())
        tx->mapping(eid_to_id_, {TxTable::EID_REVERSE, this, 0, eid.first(), eid.second()}, eid);
}

void EIDRegister::before_owner(const EngravingObject *owner) {
    if (auto *tx = recorder()) tx->mapping(side_by_ptr_, {TxTable::EID_BY_OWNER, owner}, owner);
}

void EIDRegister::before_slot(DomId id) {
    auto *tx = recorder();
    if (!tx) return;
    if (is_side_id(id)) {
        tx->entry(side_slots_, id.slot, TxTable::EID_SIDE);
    } else {
        auto &slots = pool_slots_[static_cast<unsigned char>(id.type())];
        tx->length(slots, TxTable::EID_POOL);
        if (id.index() < slots.size()) tx->entry(slots, id.index(), TxTable::EID_POOL);
    }
}

bool EIDRegister::uses_dom_pool(const EngravingObject *item) const noexcept {
    if (!item || !dom_pool_) return false;
    if (item->pool_kind() != EngravingObject::PoolKind::AuthoredPool || item->dom_id().is_null()) return false;
    LOIA_DEBUG_ASSERT(!item->dom_id().is_layout_pool());
    const Score *sc = item->score();
    return sc && sc->dom_pool() == dom_pool_;
}

const EIDRegister::PoolSlotMeta *EIDRegister::find_pool_meta(DomId id) const noexcept {
    if (id.is_null() || id.is_layout_pool() || is_side_id(id)) return nullptr;
    const auto type_idx = static_cast<unsigned char>(id.type());
    if (type_idx >= tot_element_types) return nullptr;
    const auto &vec = pool_slots_[type_idx];
    const loia::u32 idx = id.index();
    if (idx >= vec.size()) return nullptr;
    const PoolSlotMeta &meta = vec[idx];
    return meta.generation == id.generation() ? &meta : nullptr;
}

EIDRegister::PoolSlotMeta *EIDRegister::find_pool_meta_mut(DomId id) noexcept {
    return find_pool_meta(id) ? &pool_slots_[static_cast<unsigned char>(id.type())][id.index()] : nullptr;
}

const EIDRegister::SideSlot *EIDRegister::find_side_slot(DomId id) const noexcept {
    if (id.is_null() || id.is_layout_pool() || !is_side_id(id) || id.slot >= side_slots_.size()) return nullptr;
    const SideSlot &slot = side_slots_[id.slot];
    if (!slot.item || slot.generation != id.generation()) return nullptr;
    const ElementType expected = slot.item->is_score() ? ElementType::SCORE : ElementType::INVALID;
    return id.type() == expected ? &slot : nullptr;
}

EIDRegister::SideSlot *EIDRegister::find_side_slot_mut(DomId id) noexcept { return find_side_slot(id) ? &side_slots_[id.slot] : nullptr; }

DomId EIDRegister::allocate_side_slot(EngravingObject *item) {
    bump_revision();
    before_header();
    before_owner(item);
    if (auto *tx = recorder()) tx->length(side_slots_, TxTable::EID_SIDE);
    loia::u32 slot1;
    for (;;) {
        slot1 = free_side_slot_;
        if (slot1) {
            if (auto *tx = recorder()) tx->entry(side_slots_, slot1, TxTable::EID_SIDE);
            free_side_slot_ = side_slots_[slot1].next_free;
        } else {
            if (side_slots_.size() > DomId::slot_mask) loia::panic("source handle space exhausted");
            slot1 = static_cast<loia::u32>(side_slots_.size());
            side_slots_.emplace_back();
        }
        auto &candidate = side_slots_[slot1];
        const auto issued = side_floors_.issue(slot1, candidate.generation);
        if (!issued) continue;
        candidate.generation = issued;
        break;
    }
    SideSlot &slot = side_slots_[slot1];
    const auto tag = item->is_score() ? ElementType::SCORE : ElementType::INVALID;
    const DomId id = DomId::make(slot1, slot.generation, tag);
    touch(id, item);
    slot.item = item;
    slot.eid = EID::invalid();
    slot.next_free = 0;
    slot.flags = 0;
    side_by_ptr_.emplace(item, id);
    if (!item->is_score()) ++non_score_side_count_;
    return id;
}

void EIDRegister::retire_side_slot(DomId id) noexcept {
    bump_revision();
    SideSlot &slot = side_slots_[id.slot];
    slot.item = nullptr;
    slot.eid = EID::invalid();
    slot.flags = 0;
    if (slot.generation >= DomId::max_generation) return;
    ++slot.generation;
    slot.next_free = free_side_slot_;
    free_side_slot_ = id.slot;
}

EngravingObject *EIDRegister::item_from_id(DomId id) noexcept {
    if (id.is_null()) return nullptr;
    if (is_side_id(id)) {
        SideSlot *slot = find_side_slot_mut(id);
        return slot ? slot->item : nullptr;
    }
    if (!dom_pool_ || !find_pool_meta(id)) return nullptr;
    return dom_pool_->get_object(id);
}

const EngravingObject *EIDRegister::item_from_id(DomId id) const noexcept {
    if (id.is_null()) return nullptr;
    if (is_side_id(id)) {
        const SideSlot *slot = find_side_slot(id);
        return slot ? slot->item : nullptr;
    }
    if (!dom_pool_ || !find_pool_meta(id)) return nullptr;
    return static_cast<const DomPoolStore *>(dom_pool_)->get_object(id);
}

void EIDRegister::reset_slot(DomId id) {
    if (id.is_null()) return;
    if (is_side_id(id)) {
        SideSlot *slot = find_side_slot_mut(id);
        if (!slot) return;
        before_header();
        before_slot(id);
        before_owner(slot->item);
        bump_revision();
        before_reverse(slot->eid);
        if (slot->eid.is_valid()) eid_to_id_.erase(slot->eid);
        if (slot->item) {
            if (!slot->item->is_score()) --non_score_side_count_;
            side_by_ptr_.erase(slot->item);
        }
        retire_side_slot(id);
        return;
    }
    PoolSlotMeta *meta = find_pool_meta_mut(id);
    if (!meta) return;
    before_slot(id);
    bump_revision();
    before_reverse(meta->eid);
    if (meta->eid.is_valid()) eid_to_id_.erase(meta->eid);
    *meta = PoolSlotMeta{};
}

EID EIDRegister::new_eid(bool sequential) {
    // The sequential generator advances max_sequential_val_.
    bump_revision();
    for (;;) {
        if (MScore::deterministic_ids && sequential) {
            const auto candidate = EID::new_unique_sequential(max_sequential_val_);
            if (!eid_to_id_.contains(candidate) && !random_history_.contains(candidate)) return candidate;
            continue;
        }
        const auto candidate = test_id_stream ? EID::from_parts(test_id_stream->next_u64(), test_id_stream->next_u64()) : EID::new_unique();
        if (candidate.is_valid() && !eid_to_id_.contains(candidate) && random_history_.insert(candidate).second) return candidate;
    }
}

EID EIDRegister::new_eid_for_item(EngravingObject *item) {
    if (!item) return EID::invalid();
    const EID eid = new_eid();
    register_item_eid(eid, item);
    return eid;
}

bool EIDRegister::register_item_eid(const EID &eid, EngravingObject *item) {
    if (!eid.is_valid() || !item) return false;
    const auto by_eid = eid_to_id_.find(eid);
    if (by_eid != eid_to_id_.end()) {
        if (item_from_id(by_eid->second) == item) return true;
        bump_revision();
        before_header();
        ++repairs_.duplicate;
        return false;
    }
    bump_revision();

    const SourceHandle handle = enroll(*item);
    if (!handle.is_valid()) return false;
    touch(handle.id, item);

    // Allocate the new lookup before dropping the old identity.
    before_slot(handle.id);
    before_reverse(eid);
    eid_to_id_.emplace(eid, handle.id);
    if (is_side_id(handle.id)) {
        SideSlot &slot = side_slots_[handle.id.slot];
        before_reverse(slot.eid);
        if (slot.eid.is_valid()) eid_to_id_.erase(slot.eid);
        slot.eid = eid;
    } else {
        PoolSlotMeta &meta = pool_slots_[static_cast<unsigned char>(handle.id.type())][handle.id.index()];
        before_reverse(meta.eid);
        if (meta.eid.is_valid()) eid_to_id_.erase(meta.eid);
        meta.eid = eid;
    }
    if (MScore::deterministic_ids) EID::update_max_sequential_val(eid, max_sequential_val_);
    if (!MScore::deterministic_ids || eid.first() != eid.second()) random_history_.insert(eid);
    return true;
}

EID EIDRegister::resolve_carrier_eid(const EID &eid) {
    bump_revision();
    if (!eid.is_valid()) {
        before_header();
        ++repairs_.malformed;
        return EID::invalid();
    }
    if (eid_to_id_.contains(eid)) {
        before_header();
        ++repairs_.duplicate;
        return new_eid();
    }
    if (MScore::deterministic_ids) EID::update_max_sequential_val(eid, max_sequential_val_);
    if (!MScore::deterministic_ids || eid.first() != eid.second()) random_history_.insert(eid);
    return eid;
}

void EIDRegister::remove_item(const EngravingObject *item) {
    const SourceHandle handle = handle_of(item);
    if (!handle.is_valid()) return;
    touch(handle.id, item);
    before_slot(handle.id);
    bump_revision();
    if (is_side_id(handle.id)) {
        SideSlot &slot = side_slots_[handle.id.slot];
        before_reverse(slot.eid);
        if (slot.eid.is_valid()) eid_to_id_.erase(slot.eid);
        slot.eid = EID::invalid();
        slot.flags &= static_cast<loia::u8>(~flag_published);
    } else {
        PoolSlotMeta &meta = pool_slots_[static_cast<unsigned char>(handle.id.type())][handle.id.index()];
        before_reverse(meta.eid);
        if (meta.eid.is_valid()) eid_to_id_.erase(meta.eid);
        meta.eid = EID::invalid();
        meta.flags &= static_cast<loia::u8>(~flag_published);
    }
}

void EIDRegister::on_item_destroyed(const EngravingObject *item) {
    const SourceHandle handle = handle_of(item);
    if (!handle.is_valid()) return;
    touch(handle.id, item);
    reset_slot(handle.id);
}

SourceHandle EIDRegister::handle_of(const EngravingObject *item) const {
    if (!item) return {};
    if (uses_dom_pool(item)) {
        const DomId id = item->dom_id();
        return find_pool_meta(id) ? SourceHandle{document_, id} : SourceHandle{};
    }
    if (!item->is_score() && non_score_side_count_ == 0) return {};
    const auto found = side_by_ptr_.find(item);
    if (found == side_by_ptr_.end()) return {};
    const SideSlot *slot = find_side_slot(found->second);
    return slot && slot->item == item ? SourceHandle{document_, found->second} : SourceHandle{};
}

SourceHandle EIDRegister::enroll(EngravingObject &item) {
    if (const auto handle = handle_of(&item); handle.is_valid()) return handle;
    if (uses_dom_pool(&item)) {
        bump_revision();
        const DomId id = item.dom_id();
        LOIA_DEBUG_ASSERT(!id.is_layout_pool());
        auto &vec = pool_slots_[static_cast<unsigned char>(id.type())];
        const loia::u32 idx = id.index();
        before_slot(id);
        if (idx >= vec.size()) vec.resize(idx + 1u, PoolSlotMeta{});
        PoolSlotMeta &meta = vec[idx];
        if (meta.eid.is_valid()) {
            if (const auto it = eid_to_id_.find(meta.eid);
                it != eid_to_id_.end() && it->second.slot == id.slot && it->second.type() == id.type()) {
                before_reverse(meta.eid);
                eid_to_id_.erase(it);
            }
        }
        meta = PoolSlotMeta{};
        touch(id, &item);
        meta.generation = id.generation();
        return SourceHandle{document_, id};
    }
    return SourceHandle{document_, allocate_side_slot(&item)};
}

TouchedSlot EIDRegister::id_state_with_object(DomId id, const EngravingObject *obj_override, bool destroying) const {
    if (id.is_null()) return TouchedSlot{id, EID::invalid(), {}, false};

    EID eid = EID::invalid();
    loia::u8 flags = 0;
    const EngravingObject *obj = obj_override;
    if (is_side_id(id)) {
        const SideSlot *slot = find_side_slot(id);
        if (!slot) return TouchedSlot{id, EID::invalid(), {}, false};
        eid = slot->eid;
        flags = slot->flags;
        if (!obj) obj = slot->item;
    } else {
        const PoolSlotMeta *meta = find_pool_meta(id);
        if (!meta) return TouchedSlot{id, EID::invalid(), {}, false};
        eid = meta->eid;
        flags = meta->flags;
        if (!obj) obj = dom_pool_ ? static_cast<const DomPoolStore *>(dom_pool_)->get_object(id) : nullptr;
    }

    const bool live = (flags & flag_live) != 0;
    const bool pub = (flags & flag_published) != 0;
    TouchedSlot state{id, eid, {}, obj && live && pub};
    if (!state.published) return state;

    const auto &object = *obj;
    const auto *master = object.master_score();
    if (object.score() == master)
        state.placement.score = 0;
    else {
        int score_idx = 1;
        for (const auto *excerpt : master->excerpts()) {
            const auto *score = excerpt->excerpt_score();
            if (score == object.score()) {
                state.placement.score = score_idx;
                break;
            }
            if (score) ++score_idx;
        }
    }
    if (object.is_engraving_item()) {
        const auto &item = *to_engraving_item(&object);
        state.published = (!item.generated() || item.is_tie() || item.is_partial_tie() || item.is_laissez_vib()) &&
                          (!item.is_text() || destroying || !to_text_base(&item)->empty());
        // Annotations share an onset with other elements and have no exclusive
        // rhythmic slot. A new chord/rest at this tick cannot replace one.
        const bool annotation =
            (item.is_text_base() || item.is_fermata()) && item.ownership_parent() && item.ownership_parent()->is_segment();
        if (!annotation && static_cast<long long>(item.track()) >= 0) {
            // During ~EngravingItem(), derived subobjects are already destroyed;
            // avoid GeometryDispatch::tick() and read the base parent-chain tick.
            state.placement.tick = (destroying ? item.EngravingItem::tick_impl() : item.tick()).ticks();
            state.placement.track = static_cast<int>(item.track());
        }
    }
    // Spacer visibility affects enumeration, while its published handle remains usable.
    if (object.is_spacer()) {
        const auto &item = *to_engraving_item(&object);
        const auto *measure = to_measure(item.ownership_parent());
        if (!measure) {
            state.published = false;
        } else {
            const auto staff = item.staff_idx();
            state.published &= (measure->visible(staff) && item.score()->staff(staff)->show()) || measure->is_cutaway_clef(staff);
        }
    }
    return state;
}

TouchedSlot EIDRegister::id_state(DomId id, bool destroying) const { return id_state_with_object(id, nullptr, destroying); }

void EIDRegister::touch(DomId id, const EngravingObject *obj_override, bool destroying) {
    if (!tracking_ || id.is_null()) return;
    if (touched_ids_.insert(id).second) touched_.push_back(id_state_with_object(id, obj_override, destroying));
}

void EIDRegister::touch(const EngravingObject &item) {
    if (!tracking_) return;
    const auto handle = handle_of(&item);
    if (handle.is_valid()) touch(handle.id, &item);
}

void EIDRegister::touch_destroying(const EngravingItem &item) {
    if (!tracking_) return;
    const auto handle = handle_of(&item);
    if (handle.is_valid()) touch(handle.id, &item, true);
}

void EIDRegister::set_live(EngravingObject &item, bool live) {
    const auto handle = enroll(item);
    if (!handle.is_valid()) return;
    loia::u8 &flags = is_side_id(handle.id) ? side_slots_[handle.id.slot].flags :
                                              pool_slots_[static_cast<unsigned char>(handle.id.type())][handle.id.index()].flags;
    const bool was_live = (flags & flag_live) != 0;
    if (was_live == live) return;
    before_slot(handle.id);
    bump_revision();
    touch(handle.id, &item);
    if (live)
        flags |= flag_live;
    else
        flags &= static_cast<loia::u8>(~flag_live);
}

EngravingObject *EIDRegister::live_item(SourceHandle handle) {
    if (handle.document != document_ || !handle.is_valid()) return nullptr;
    if (is_side_id(handle.id)) {
        SideSlot *slot = find_side_slot_mut(handle.id);
        return slot && (slot->flags & flag_live) != 0 ? slot->item : nullptr;
    }
    const PoolSlotMeta *meta = find_pool_meta(handle.id);
    if (!meta || (meta->flags & flag_live) == 0 || !dom_pool_) return nullptr;
    return dom_pool_->get_object(handle.id);
}

const EngravingObject *EIDRegister::live_item(SourceHandle handle) const {
    if (handle.document != document_ || !handle.is_valid()) return nullptr;
    if (is_side_id(handle.id)) {
        const SideSlot *slot = find_side_slot(handle.id);
        return slot && (slot->flags & flag_live) != 0 ? slot->item : nullptr;
    }
    const PoolSlotMeta *meta = find_pool_meta(handle.id);
    if (!meta || (meta->flags & flag_live) == 0 || !dom_pool_) return nullptr;
    return static_cast<const DomPoolStore *>(dom_pool_)->get_object(handle.id);
}

bool EIDRegister::published(SourceHandle handle) const {
    if (handle.document != document_ || !handle.is_valid()) return false;
    if (is_side_id(handle.id)) {
        const SideSlot *slot = find_side_slot(handle.id);
        return slot && (slot->flags & flag_published) != 0;
    }
    const PoolSlotMeta *meta = find_pool_meta(handle.id);
    return meta && (meta->flags & flag_published) != 0 && dom_pool_ && dom_pool_->get_object(handle.id) != nullptr;
}

void EIDRegister::publish(EngravingObject &item, bool published) {
    const auto handle = handle_of(&item);
    if (!handle.is_valid()) return;
    loia::u8 &flags = is_side_id(handle.id) ? side_slots_[handle.id.slot].flags :
                                              pool_slots_[static_cast<unsigned char>(handle.id.type())][handle.id.index()].flags;
    const bool was_published = (flags & flag_published) != 0;
    if (was_published == published) return;
    before_slot(handle.id);
    bump_revision();
    touch(handle.id, &item);
    if (published)
        flags |= flag_published;
    else
        flags &= static_cast<loia::u8>(~flag_published);
}

EngravingObject *EIDRegister::item_from_handle(SourceHandle handle) {
    if (handle.document != document_ || !handle.is_valid()) return nullptr;
    return item_from_id(handle.id);
}

const EngravingObject *EIDRegister::item_from_handle(SourceHandle handle) const {
    if (handle.document != document_ || !handle.is_valid()) return nullptr;
    return item_from_id(handle.id);
}

EngravingObject *EIDRegister::item_from_eid(const EID &eid) { return item_from_handle(handle_from_eid(eid)); }

const EngravingObject *EIDRegister::item_from_eid(const EID &eid) const { return item_from_handle(handle_from_eid(eid)); }

SourceHandle EIDRegister::handle_from_eid(const EID &eid) const {
    const auto found = eid_to_id_.find(eid);
    return found == eid_to_id_.end() ? SourceHandle{} : SourceHandle{document_, found->second};
}

EID EIDRegister::eid_from_item(const EngravingObject *item) const {
    const SourceHandle handle = handle_of(item);
    if (!handle.is_valid()) return EID::invalid();
    if (is_side_id(handle.id)) {
        const SideSlot *slot = find_side_slot(handle.id);
        return slot ? slot->eid : EID::invalid();
    }
    const PoolSlotMeta *meta = find_pool_meta(handle.id);
    return meta ? meta->eid : EID::invalid();
}

EIDRepairCount EIDRegister::repairs() const { return repairs_; }

loia::Vec<loia::Pair<EID, const EngravingObject *>> EIDRegister::entries() const {
    loia::Vec<loia::Pair<EID, const EngravingObject *>> result;
    result.reserve(eid_to_id_.size());
    for (const auto &[eid, id] : eid_to_id_) result.push_back({eid, item_from_id(id)});
    return result;
}

loia::usize EIDRegister::size() const { return eid_to_id_.size(); }
