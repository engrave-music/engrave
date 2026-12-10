/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once

#include <loia/small_vec.h>
#include <loia/traits.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "../dom/domid.h"
#include "../dom/smalllinklist.h"

namespace mu::engraving {

struct DomPoolStore;
struct EngravingObject;

struct LinkGroup {
    loia::SmallVec<DomId, 2> members;
    loia::u32 next_free = 0;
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
    loia::u32 create_group(DomId first, DomId second);
    void add_member(loia::u32 group_id, DomId member);
    void remove_member(loia::u32 group_id, DomId member) noexcept;
    loia::u32 merge_groups(loia::u32 dst_group_id, loia::u32 src_group_id);

    loia::usize group_size(loia::u32 group_id) const noexcept;
    bool contains(loia::u32 group_id, DomId member) const noexcept;
    SmallLinkList members(loia::u32 group_id) const;
    EngravingObject *main_element(loia::u32 group_id) const;

    inline loia::u32 live_group_count() const noexcept { return live_group_count_; }

private:
    friend struct CheckpointAccess;
    loia::u32 allocate_group();
    void free_group(loia::u32 group_id) noexcept;
    EngravingObject *resolve(DomId id) const noexcept;

    const DomPoolStore *dom_pool_ = nullptr;
    loia::Vec<LinkGroup> groups_; // index 0 is unused sentinel (group_id == 0 is unlinked)
    loia::u32 free_head_ = 0;
    loia::u32 live_group_count_ = 0;
};

} // namespace mu::engraving
