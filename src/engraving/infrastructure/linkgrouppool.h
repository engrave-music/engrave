/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once

#include <cstddef>
#include <cstdint>

#include <loia/small_vec.h>
#include <loia/traits.h>
#include <loia/vec.h>

#include "../dom/domid.h"
#include "../dom/smalllinklist.h"

namespace mu::engraving {

struct DomPoolStore;
struct EngravingObject;

struct LinkGroup {
    loia::SmallVec<DomId, 2> members;
    uint32_t next_free = 0;
};

static_assert(loia::is_nothrow_move_constructible_v<LinkGroup>);
static_assert(loia::is_nothrow_move_assignable_v<LinkGroup>);
static_assert(loia::is_nothrow_destructible_v<LinkGroup>);

struct LinkGroupPool {
    explicit LinkGroupPool(const DomPoolStore *dom_pool = nullptr);
    ~LinkGroupPool() noexcept;
    LinkGroupPool(const LinkGroupPool &) = delete;
    LinkGroupPool &operator=(const LinkGroupPool &) = delete;

    // 1-based group id; 0 means unlinked.
    uint32_t create_group(DomId first, DomId second);
    void add_member(uint32_t group_id, DomId member);
    void remove_member(uint32_t group_id, DomId member) noexcept;
    uint32_t merge_groups(uint32_t dst_group_id, uint32_t src_group_id);

    size_t group_size(uint32_t group_id) const noexcept;
    bool contains(uint32_t group_id, DomId member) const noexcept;
    SmallLinkList members(uint32_t group_id) const;
    EngravingObject *main_element(uint32_t group_id) const;

    uint32_t live_group_count() const noexcept { return live_group_count_; }

private:
    friend struct CheckpointAccess;
    uint32_t allocate_group();
    void free_group(uint32_t group_id) noexcept;
    EngravingObject *resolve(DomId id) const noexcept;

    const DomPoolStore *dom_pool_ = nullptr;
    loia::Vec<LinkGroup> groups_; // index 0 is unused sentinel (group_id == 0 is unlinked)
    uint32_t free_head_ = 0;
    uint32_t live_group_count_ = 0;
};

} // namespace mu::engraving
