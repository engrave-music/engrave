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
#pragma once

#include <loia/array.h>
#include <loia/hash_map.h>
#include <loia/span.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "../dom/domid.h"
#include "../types/types.h"
#include "eid.h"
#include "sourcehandle.h"

namespace mu::engraving {
struct DomPoolStore;
struct EngravingItem;
struct EngravingObject;

// EIDs in the input that could not be used as they were: the text was not a valid
// id, or another element already had it. The reader repairs both, so these count
// load-time repairs, not a live inconsistency.
struct EIDRepairCount {
    loia::usize malformed = 0;
    loia::usize duplicate = 0;

    bool any() const { return malformed > 0 || duplicate > 0; }
};

struct IdPlacement {
    int score = -1;
    int tick = -1;
    int track = -1;

    friend constexpr bool operator==(const IdPlacement &, const IdPlacement &) noexcept = default;
    friend constexpr bool operator!=(const IdPlacement &, const IdPlacement &) noexcept = default;

    friend constexpr bool operator<(const IdPlacement &a, const IdPlacement &b) noexcept {
        if (a.score != b.score) return a.score < b.score;
        if (a.tick != b.tick) return a.tick < b.tick;
        return a.track < b.track;
    }

    friend constexpr bool operator<=(const IdPlacement &a, const IdPlacement &b) noexcept { return !(b < a); }

    friend constexpr bool operator>(const IdPlacement &a, const IdPlacement &b) noexcept { return b < a; }

    friend constexpr bool operator>=(const IdPlacement &a, const IdPlacement &b) noexcept { return !(a < b); }
};

struct TouchedSlot {
    DomId id;
    EID eid;
    IdPlacement placement;
    bool published;
};

struct EIDRegister {
    explicit EIDRegister(const DomPoolStore *dom_pool = nullptr);

    loia::u64 document_id() const noexcept { return document_; }

    EID new_eid(bool sequential = true);
    EID new_eid_for_item(const EngravingObject *item);
    // False, and neither identity touched, when the EID already belongs to another
    // element; the caller gives the element a fresh EID instead.
    bool register_item_eid(const EID &eid, const EngravingObject *item);
    // Validate and resolve an authored child carrier EID without enrolling a DOM object.
    EID resolve_carrier_eid(const EID &eid);
    void remove_item(const EngravingObject *item);
    void on_item_destroyed(const EngravingObject *item);
    void reset_slot(DomId id);

    void note_malformed_eid() { ++repairs_.malformed; }

    EIDRepairCount repairs() const;

    EngravingObject *item_from_eid(const EID &eid) const;
    SourceHandle handle_from_eid(const EID &eid) const;
    EID eid_from_item(const EngravingObject *item) const;
    SourceHandle handle_of(const EngravingObject *item) const;
    EngravingObject *item_from_handle(SourceHandle handle) const;
    EngravingObject *live_item(SourceHandle handle) const;
    bool published(SourceHandle handle) const;

    SourceHandle enroll(EngravingObject &item);
    void set_live(EngravingObject &item, bool live);
    void publish(EngravingObject &item, bool published = true);
    void touch(const EngravingObject &item);
    void touch_destroying(const EngravingItem &item);

    bool tracking_ids() const { return tracking_; }

    void begin_id_diff() {
        touched_.clear();
        tracking_ = true;
    }

    void end_id_diff() {
        tracking_ = false;
        touched_.clear();
    }

    loia::Span<const TouchedSlot> touched_slots() const { return touched_; }

    TouchedSlot id_state(DomId id, bool destroying = false) const;

    bool membership_ready() const { return membership_ready_; }

    void begin_membership() { membership_ready_ = true; }

    // Every pair in the register, for the id bijection checks of the tests.
    loia::Vec<loia::Pair<EID, const EngravingObject *>> entries() const;
    loia::usize size() const;

private:
    friend struct CheckpointAccess;
    EIDRegister(const EIDRegister &) = delete;
    EIDRegister &operator=(const EIDRegister &) = delete;

    static constexpr loia::u8 flag_live = 1u << 0;
    static constexpr loia::u8 flag_published = 1u << 1;

    struct PoolSlotMeta {
        EID eid = EID::invalid();
        loia::u32 generation = 0; // 0 = unenrolled; matches DomId::generation() when enrolled
        loia::u8 flags = 0;
    };

    struct SideSlot {
        EngravingObject *item = nullptr;
        EID eid = EID::invalid();
        loia::u32 generation = 1;
        loia::u32 next_free = 0;
        loia::u8 flags = 0;
    };

    static constexpr bool is_side_id(DomId id) noexcept {
        const ElementType t = id.type();
        return t == ElementType::SCORE || t == ElementType::INVALID;
    }

    bool uses_dom_pool(const EngravingObject *item) const noexcept;
    const PoolSlotMeta *find_pool_meta(DomId id) const noexcept;
    PoolSlotMeta *find_pool_meta_mut(DomId id) noexcept;
    const SideSlot *find_side_slot(DomId id) const noexcept;
    SideSlot *find_side_slot_mut(DomId id) noexcept;
    DomId allocate_side_slot(EngravingObject *item);
    void retire_side_slot(DomId id) noexcept;
    EngravingObject *item_from_id(DomId id) const noexcept;
    TouchedSlot id_state_with_object(DomId id, const EngravingObject *obj_override, bool destroying) const;
    void touch(DomId id, const EngravingObject *obj_override = nullptr, bool destroying = false);

    loia::u64 document_ = 0;
    const DomPoolStore *dom_pool_ = nullptr;
    loia::Array<loia::Vec<PoolSlotMeta>, tot_element_types> pool_slots_;
    loia::Vec<SideSlot> side_slots_;
    loia::u32 free_side_slot_ = 0;
    loia::HashMap<const EngravingObject *, DomId> side_by_ptr_;
    loia::u32 non_score_side_count_ = 0;
    loia::HashMap<EID, DomId> eid_to_id_;
    bool membership_ready_ = false;
    bool tracking_ = false;
    loia::Vec<TouchedSlot> touched_;

    EIDRepairCount repairs_;

    loia::u64 max_val_test_mode_ = 0;
};
} // namespace mu::engraving
