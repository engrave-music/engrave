module;
#include <loia/macros/assert.h>

module engrave.score.dom:impl_linkgrouppool;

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

/* SPDX-License-Identifier: GPL-3.0-only */

namespace engrave::score {

LinkGroupPool::LinkGroupPool(DomPoolStore *dom_pool) : dom_pool_(dom_pool) {
    groups_.emplace_back(); // slot 0 is reserved for unlinked
}

LinkGroupPool::~LinkGroupPool() noexcept { LOIA_DEBUG_ASSERT(live_group_count_ == 0); }

EngravingObject *LinkGroupPool::resolve(DomId id) noexcept {
    LOIA_DEBUG_ASSERT(id.is_null() || !id.is_layout_pool());
    return dom_pool_ ? dom_pool_->get_object(id) : nullptr;
}

const EngravingObject *LinkGroupPool::resolve(DomId id) const noexcept {
    LOIA_DEBUG_ASSERT(id.is_null() || !id.is_layout_pool());
    return dom_pool_ ? static_cast<const DomPoolStore *>(dom_pool_)->get_object(id) : nullptr;
}

void LinkGroupPool::before_group(loia::u32 id) {
    if (!dom_pool_ || !dom_pool_->recorder) return;
    auto &tx = *dom_pool_->recorder;
    tx.field(free_head_, TxTable::LINK_HEADER);
    tx.field(live_group_count_, TxTable::LINK_HEADER);
    tx.length(groups_, TxTable::LINK_HEADER);

    struct LinkBefore {
        LinkGroupPool &pool;
        loia::u32 index, next;

        void restore() noexcept { pool.groups_[index].next_free = next; }
    };

    if (id) tx.save<LinkBefore>({TxTable::LINK_GROUP, this, 0, id}, *this, id, groups_[id].next_free);
}

void LinkGroupPool::before_members(loia::u32 id, loia::usize pos, loia::usize removed, loia::usize inserted) {
    if (dom_pool_ && dom_pool_->recorder)
        dom_pool_->recorder->before_splice([this, id]() -> auto & { return groups_[id].members; }, pos, removed, inserted);
}

loia::u32 LinkGroupPool::allocate_group() {
    loia::u32 gid = free_head_;
    before_group(gid);
    if (gid != 0) {
        free_head_ = groups_[gid].next_free;
        groups_[gid].next_free = 0;
        groups_[gid].members.clear();
    } else {
        if (groups_.size() >= loia::max_value<loia::u32>()) {
            loia::panic("link group pool exhausted");
        }
        gid = static_cast<loia::u32>(groups_.size());
        groups_.emplace_back();
    }
    ++live_group_count_;
    return gid;
}

void LinkGroupPool::free_group(loia::u32 group_id) noexcept {
    LOIA_DEBUG_ASSERT(group_id != 0 && group_id < groups_.size());
    LOIA_DEBUG_ASSERT(live_group_count_ > 0);
    before_group(group_id);
    before_members(group_id, 0, groups_[group_id].members.size(), 0);
    groups_[group_id].members.clear();
    groups_[group_id].next_free = free_head_;
    free_head_ = group_id;
    --live_group_count_;
}

loia::u32 LinkGroupPool::create_group(DomId first, DomId second) {
    LOIA_DEBUG_ASSERT(!first.is_null() && !second.is_null() && first != second);
    LOIA_DEBUG_ASSERT(!first.is_layout_pool() && !second.is_layout_pool());
    const loia::u32 gid = allocate_group();
    auto &m = groups_[gid].members;
    before_members(gid, 0, 0, 2);
    m.push_back(first);
    m.push_back(second);
    return gid;
}

void LinkGroupPool::add_member(loia::u32 group_id, DomId member) {
    LOIA_DEBUG_ASSERT(group_id != 0 && group_id < groups_.size());
    LOIA_DEBUG_ASSERT(!member.is_null() && !member.is_layout_pool());
    LOIA_DEBUG_ASSERT(!contains(group_id, member));
    before_members(group_id, groups_[group_id].members.size(), 0, 1);
    groups_[group_id].members.push_back(member);
}

void LinkGroupPool::remove_member(loia::u32 group_id, DomId member) noexcept {
    if (group_id == 0 || group_id >= groups_.size()) {
        return;
    }
    LinkGroup &group = groups_[group_id];
    bool erased = false;
    for (loia::usize i = 0; i < group.members.size(); ++i) {
        if (group.members[i] == member) {
            before_members(group_id, i, 1, 0);
            group.members.erase(group.members.begin() + i);
            erased = true;
            break;
        }
    }
    if (!erased) {
        return;
    }
    if (group.members.empty()) {
        free_group(group_id);
        return;
    }
    if (group.members.size() == 1) {
        if (EngravingObject *survivor = resolve(group.members[0])) {
            survivor->before_write();
            survivor->link_group_id_ = 0;
            free_group(group_id);
        }
        // If survivor is currently mid-destruction (already unmarked in TypedDomPool),
        // retain the 1-entry group until survivor's ~EngravingObject() removes its DomId.
    }
}

loia::u32 LinkGroupPool::merge_groups(loia::u32 dst_group_id, loia::u32 src_group_id) {
    if (dst_group_id == 0) return src_group_id;
    if (src_group_id == 0 || dst_group_id == src_group_id) return dst_group_id;
    LOIA_DEBUG_ASSERT(dst_group_id < groups_.size() && src_group_id < groups_.size());
    LinkGroup &dst = groups_[dst_group_id];
    LinkGroup &src = groups_[src_group_id];
    for (DomId id : src.members) {
        if (!contains(dst_group_id, id)) {
            before_members(dst_group_id, dst.members.size(), 0, 1);
            dst.members.push_back(id);
        }
        if (EngravingObject *obj = resolve(id)) {
            obj->before_write();
            obj->link_group_id_ = dst_group_id;
        }
    }
    for (DomId id : src.members) {
        if (auto *obj = resolve(id); obj && obj->is_spanner()) obj->score()->spanner_map().change_group_or_links(SpannerId{id});
    }
    free_group(src_group_id);
    return dst_group_id;
}

loia::usize LinkGroupPool::group_size(loia::u32 group_id) const noexcept {
    if (group_id == 0 || group_id >= groups_.size()) {
        return 0;
    }
    return groups_[group_id].members.size();
}

bool LinkGroupPool::contains(loia::u32 group_id, DomId member) const noexcept {
    if (group_id == 0 || group_id >= groups_.size() || member.is_null()) {
        return false;
    }
    for (DomId id : groups_[group_id].members) {
        if (id == member) {
            return true;
        }
    }
    return false;
}

SmallLinkList LinkGroupPool::members(loia::u32 group_id) {
    SmallLinkList result;
    if (group_id == 0 || group_id >= groups_.size()) {
        return result;
    }
    for (DomId id : groups_[group_id].members) {
        if (EngravingObject *obj = resolve(id)) {
            result.push_back(obj);
        }
    }
    return result;
}

ConstLinkList LinkGroupPool::members(loia::u32 group_id) const {
    ConstLinkList result;
    if (group_id == 0 || group_id >= groups_.size()) {
        return result;
    }
    for (DomId id : groups_[group_id].members) {
        if (const EngravingObject *obj = resolve(id)) {
            result.push_back(obj);
        }
    }
    return result;
}

namespace {
template <typename LinkList>
auto main_element_from_list(const LinkList &list) -> typename LinkList::value_type {
    if (list.empty()) {
        return nullptr;
    }
    const MasterScore *ms = list.front()->score()->master_score();
    const bool elements = list.front()->is_engraving_item();
    const bool staves = list.front()->is_staff();

    const auto earlier = [ms, elements, staves](const EngravingObject *s1, const EngravingObject *s2) -> bool {
        if (s1->score() == ms && s2->score() != ms) {
            return true;
        }
        if (s1->score() != s2->score()) {
            return false;
        }
        if (staves) {
            return to_staff(s1)->idx() < to_staff(s2)->idx();
        }
        if (elements) {
            const EngravingItem *e1 = to_engraving_item(s1);
            const EngravingItem *e2 = to_engraving_item(s2);
            const track_idx_t tr1 = e1->track();
            const track_idx_t tr2 = e2->track();
            if (tr1 == tr2) {
                const Fraction tick1 = e1->tick();
                const Fraction tick2 = e2->tick();
                if (tick1 == tick2) {
                    const Measure *m1 = e1->find_measure();
                    const Measure *m2 = e2->find_measure();
                    if (!m1 || !m2) {
                        return false;
                    }

                    // MM rests are written to MSCX in the following order:
                    // 1) first measure of MM rest (m->has_mm_rest() == true);
                    // 2) MM rest itself (m->is_mm_rest() == true);
                    // 3) other measures of MM rest (m->has_mm_rest() == false).
                    if (m1->is_mm_rest() == m2->is_mm_rest()) {
                        return false;
                    }

                    bool mm_rests_written = e1->style().style_b(Sid::CREATE_MULTI_MEASURE_RESTS);
                    if (m1->tick() == m2->tick()) {
                        bool one_is_mm_rest_covering_other = m1->mm_rest() == m2 || m2->mm_rest() == m1;
                        mm_rests_written &= one_is_mm_rest_covering_other;
                    }

                    if (m1->is_mm_rest()) {
                        return mm_rests_written && !m2->has_mm_rest();
                    }
                    if (m2->is_mm_rest()) {
                        return !mm_rests_written || m1->has_mm_rest();
                    }
                    return false;
                }
                return tick1 < tick2;
            }
            return tr1 < tr2;
        }
        return false;
    };

    auto best = list.front();
    for (loia::usize i = 1; i < list.size(); ++i) {
        if (earlier(list[i], best)) {
            best = list[i];
        }
    }
    return best;
}
} // namespace

EngravingObject *LinkGroupPool::main_element(loia::u32 group_id) { return main_element_from_list(members(group_id)); }

const EngravingObject *LinkGroupPool::main_element(loia::u32 group_id) const { return main_element_from_list(members(group_id)); }

} // namespace engrave::score
