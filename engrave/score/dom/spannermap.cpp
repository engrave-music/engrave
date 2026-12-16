module;
#include <loia/macros/assert.h>

#include "engrave/base/macros/global.h"

module engrave.score.dom:impl_spannermap;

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

namespace engrave::score {

namespace spanner_index {
using Index = loia::u32;
using Word = loia::u64;
constexpr Index leaf_tag = 1u << 31;
constexpr Index capacity = 32;

// One-based handles. Zero is empty in every arena, including the free chains.
template <typename T>
struct Arena {
    loia::Vec<T> slots;
    Index free_head = 0;

    const DomPoolStore *store = nullptr;
    TxTable table = TxTable::OCCURRENCE;

    TransactionJournal *recorder() const noexcept { return store ? store->recorder : nullptr; }

    T &edit(Index i) noexcept {
        if (auto *tx = recorder()) tx->entry(slots, i - 1, table);
        return slots[i - 1];
    }

    const T &operator[](Index i) const noexcept { return slots[i - 1]; }

    Index allocate() {
        if (auto *tx = recorder()) {
            tx->field(free_head, table);
            tx->length(slots, table);
        }
        if (free_head) {
            Index i = free_head;
            free_head = (*this)[i].free_next;
            return i;
        }
        if (slots.size() >= leaf_tag - 1) loia::panic("spanner arena exhausted");
        slots.emplace_back();
        return static_cast<Index>(slots.size());
    }

    void release(Index i) {
        if (auto *tx = recorder()) tx->field(free_head, table);
        edit(i).free_next = free_head;
        free_head = i;
    }
};

enum struct Order { REGISTRY, MEMBERSHIP, STAFF, GROUP, REGULAR, CLIPPED };

// Most significant field first. No object representation or padding participates.
struct RadixKey {
    loia::Array<Word, 4> words{};

    bool operator<(const RadixKey &other) const noexcept {
        for (int i = 0; i < 4; ++i) {
            if (words[i] != other.words[i]) return words[i] < other.words[i];
        }
        return false;
    }

    unsigned difference(const RadixKey &other) const noexcept {
        for (unsigned i = 0; i < 4; ++i) {
            if (Word delta = words[i] ^ other.words[i]) return i * 64 + __builtin_clzll(delta);
        }
        return 256;
    }

    unsigned side(unsigned bit) const noexcept { return (words[bit / 64] >> (63 - bit % 64)) & 1; }
};

Word bias(int tick) noexcept { return static_cast<Index>(tick) ^ 0x80000000u; }

Word handle(SpannerId id) noexcept { return (Word{id.id.slot} << 32) | id.id.gen_type; }

struct Occ {
    SpannerId id;
    Word sequence = 0;
    Word part = 0;
    Word staff = 0;
    int registered = 0;
    int x = 0;
    int start = 0;
    int stop = 0;
    int clipped = 0;
    bool grouped = false;
    // Thread the registry for linear traversal across leaf splits and endpoint changes.
    Index prev = 0, next = 0, free_next = 0;

    RadixKey key(Order order) const noexcept {
        const Word r = bias(registered);
        switch (order) {
            case Order::REGISTRY: return {{0, 0, r, sequence}};
            case Order::MEMBERSHIP: return {{handle(id), 0, r, sequence}};
            case Order::STAFF: return {{staff, 0, r, sequence}};
            case Order::REGULAR: return {{(bias(start) << 32) | bias(stop), 0, r, sequence}};
            default: {
                // Source (grouped, part, type, R) fits in the last three words.
                const Word endpoints = order == Order::CLIPPED ? (bias(start) << 32) | bias(clipped) : 0;
                const Word prefix = (Word{grouped} << 63) | (part >> 1);
                const Word type = grouped ? static_cast<loia::u8>(id.type()) : 0;
                return {{endpoints, prefix, (part << 63) | (type << 32) | r, sequence}};
            }
        }
    }

    bool same_group(const Occ &other) const noexcept {
        return grouped && other.grouped && part == other.part && id.type() == other.id.type();
    }
};

struct Bounds {
    int min_start, max_start, min_stop, max_stop;

    static Bounds hull(Bounds a, Bounds b) noexcept {
        return {loia::min(a.min_start, b.min_start), loia::max(a.max_start, b.max_start), loia::min(a.min_stop, b.min_stop),
                loia::max(a.max_stop, b.max_stop)};
    }
};

struct Neighbors {
    Index before = 0, at = 0, after = 0;
};

struct NoBounds {};

template <Order order>
struct Radix {
    static constexpr bool report = order == Order::REGULAR || order == Order::CLIPPED;
    using Box = loia::conditional_t<report, Bounds, NoBounds>;

    struct Summary {
        [[no_unique_address]] Box box{};
        Index first = 0, last = 0;
        Index free_next = 0;
    };

    struct Fork : Summary {
        loia::Array<Index, 2> child{};
        loia::u16 bit = 0;
    };

    struct Leaf : Summary {
        loia::Array<Index, capacity> ids{};
        loia::Array<int, report ? capacity : 0> starts{}, stops{};
        Index size = 0;
    };

    Arena<Fork> forks;
    Arena<Leaf> leaves;
    Index root = 0;

    void bind(const DomPoolStore *store) {
        forks.store = leaves.store = store;
        forks.table = TxTable::FORK;
        leaves.table = TxTable::LEAF;
    }

    const Summary &summary(Index node) const noexcept {
        if (node & leaf_tag) return leaves[node ^ leaf_tag];
        return forks[node];
    }

    void join(Index node) {
        auto &fork = forks.edit(node);
        const auto &left = summary(fork.child[0]);
        const auto &right = summary(fork.child[1]);
        fork.first = left.first;
        fork.last = right.last;
        if constexpr (report) fork.box = Bounds::hull(left.box, right.box);
    }

    // Repack just one run. The views read endpoints without chasing occurrence handles.
    static void pack(Leaf &leaf, const Arena<Occ> &rows, const Index *ids, Index n) {
        leaf.size = n;
        leaf.first = ids[0];
        leaf.last = ids[n - 1];
        for (Index i = 0; i < n; ++i) {
            leaf.ids[i] = ids[i];
            if constexpr (report) {
                const Occ &row = rows[ids[i]];
                int start = leaf.starts[i] = row.start;
                int stop = leaf.stops[i] = order == Order::CLIPPED ? row.clipped : row.stop;
                Bounds lane{start, start, stop, stop};
                leaf.box = i ? Bounds::hull(leaf.box, lane) : lane;
            }
        }
    }

    static Index position(const Leaf &leaf, const Arena<Occ> &rows, const RadixKey &key) {
        Index lo = 0, hi = leaf.size;
        while (lo < hi) {
            Index mid = (lo + hi) / 2;
            if (rows[leaf.ids[mid]].key(order) < key)
                lo = mid + 1;
            else
                hi = mid;
        }
        return lo;
    }

    // Return the neighbors of an exact key, or bracket a missing key with before/after.
    Neighbors locate(const Arena<Occ> &rows, const RadixKey &key) const {
        Neighbors result;
        Index node = root;
        if (!node) return result;
        while (!(node & leaf_tag)) {
            const auto &fork = forks[node];
            const unsigned diff = key.difference(rows[fork.first].key(order));
            if (diff < fork.bit) {
                if (key.side(diff))
                    result.before = fork.last;
                else
                    result.after = fork.first;
                return result;
            }
            const unsigned side = key.side(fork.bit);
            if (side)
                result.before = summary(fork.child[0]).last;
            else
                result.after = summary(fork.child[1]).first;
            node = fork.child[side];
        }
        const Leaf &leaf = leaves[node ^ leaf_tag];
        Index i = position(leaf, rows, key);
        if (i) result.before = leaf.ids[i - 1];
        if (i < leaf.size && !(key < rows[leaf.ids[i]].key(order))) result.at = leaf.ids[i++];
        if (i < leaf.size) result.after = leaf.ids[i];
        return result;
    }

    Index lower_bound(const Arena<Occ> &rows, const RadixKey &key) const {
        const auto n = locate(rows, key);
        return n.at ? n.at : n.after;
    }

    Index run(const Arena<Occ> &rows, const Index *ids, Index size) {
        Index i = leaves.allocate();
        pack(leaves.edit(i), rows, ids, size);
        return i | leaf_tag;
    }

    Index branch(unsigned bit, Index left, Index right) {
        Index i = forks.allocate();
        auto &f = forks.edit(i);
        f.bit = static_cast<loia::u16>(bit);
        f.child[0] = left;
        f.child[1] = right;
        join(i);
        return i;
    }

    Index insert_run(Index node, const Arena<Occ> &rows, Index id, const RadixKey &key) {
        Leaf &leaf = leaves.edit(node ^ leaf_tag);
        Index i = position(leaf, rows, key);
        Index n = leaf.size + 1;
        loia::Array<Index, capacity + 1> ids;
        for (Index j = 0; j < i; ++j) ids[j] = leaf.ids[j];
        ids[i] = id;
        for (Index j = i + 1; j < n; ++j) ids[j] = leaf.ids[j - 1];
        if (n <= capacity) {
            pack(leaf, rows, ids.data(), n);
            return node;
        }
        const unsigned bit = rows[ids[0]].key(order).difference(rows[ids[n - 1]].key(order));
        LOIA_DEBUG_ASSERT(bit < 256);
        Index cut = 1;
        while (!rows[ids[cut]].key(order).side(bit)) ++cut;
        pack(leaf, rows, ids.data(), cut);
        return branch(bit, node, run(rows, ids.data() + cut, n - cut));
    }

    Index insert_at(Index node, const Arena<Occ> &rows, Index id, const RadixKey &key) {
        if (!node) return run(rows, &id, 1);
        if (node & leaf_tag) return insert_run(node, rows, id, key);
        const unsigned bit = forks[node].bit;
        const unsigned diff = key.difference(rows[forks[node].first].key(order));
        if (diff < bit) {
            const Index single = run(rows, &id, 1);
            return key.side(diff) ? branch(diff, node, single) : branch(diff, single, node);
        }
        const unsigned side = key.side(bit);
        // Recursion may grow either arena. Reacquire by index on the way up.
        Index child = insert_at(forks[node].child[side], rows, id, key);
        forks.edit(node).child[side] = child;
        join(node);
        return node;
    }

    Index erase_at(Index node, const Arena<Occ> &rows, Index id, const RadixKey &key) {
        if (node & leaf_tag) {
            auto &leaf = leaves.edit(node ^ leaf_tag);
            Index i = position(leaf, rows, key);
            LOIA_DEBUG_ASSERT(i < leaf.size && leaf.ids[i] == id);
            if (leaf.size == 1) {
                leaves.release(node ^ leaf_tag);
                return 0;
            }
            for (++i; i < leaf.size; ++i) leaf.ids[i - 1] = leaf.ids[i];
            pack(leaf, rows, leaf.ids.data(), leaf.size - 1);
            return node;
        }
        auto &fork = forks.edit(node);
        const unsigned side = key.side(fork.bit);
        fork.child[side] = erase_at(fork.child[side], rows, id, key);
        if (!fork.child[side]) {
            Index sibling = fork.child[1 - side];
            forks.release(node);
            return sibling;
        }
        if ((fork.child[0] & leaf_tag) && (fork.child[1] & leaf_tag)) {
            auto &left = leaves.edit(fork.child[0] ^ leaf_tag);
            const auto &right = leaves[fork.child[1] ^ leaf_tag];
            if (left.size + right.size <= capacity) {
                for (Index j = 0; j < right.size; ++j) left.ids[left.size + j] = right.ids[j];
                pack(left, rows, left.ids.data(), left.size + right.size);
                Index merged = fork.child[0];
                leaves.release(fork.child[1] ^ leaf_tag);
                forks.release(node);
                return merged;
            }
        }
        join(node);
        return node;
    }

    void insert(const Arena<Occ> &rows, Index id) {
        if (auto *tx = rows.recorder()) tx->field(root, TxTable::RADIX_ROOT);
        root = insert_at(root, rows, id, rows[id].key(order));
    }

    void erase(const Arena<Occ> &rows, Index id) {
        if (auto *tx = rows.recorder()) tx->field(root, TxTable::RADIX_ROOT);
        root = erase_at(root, rows, id, rows[id].key(order));
    }

    template <typename Emit>
    void visit(Index node, int lo, int hi, bool contained, bool all, const Emit &emit) const {
        if (!node) return;
        if (!all) {
            const Bounds &b = summary(node).box;
            if (contained) {
                if (b.max_start < lo || b.min_stop > hi) return;
                all = b.min_start >= lo && b.max_stop <= hi;
            } else {
                if (b.min_start > hi || b.max_stop < lo) return;
                all = b.max_start <= hi && b.min_stop >= lo;
            }
        }
        if (node & leaf_tag) {
            const auto &leaf = leaves[node ^ leaf_tag];
            for (Index i = 0; i < leaf.size; ++i) {
                int s = leaf.starts[i], e = leaf.stops[i];
                if (all || (contained ? s >= lo && e <= hi : s <= hi && e >= lo)) emit(s, e, leaf.ids[i]);
            }
            return;
        }
        const auto &fork = forks[node];
        visit(fork.child[0], lo, hi, contained, all, emit);
        visit(fork.child[1], lo, hi, contained, all, emit);
    }
};
} // namespace spanner_index

using namespace spanner_index;

struct SpannerMap::Data {
    Score *score = nullptr;
    Word sequence = 0;
    Index count = 0;
    Arena<Occ> rows;
    Radix<Order::REGISTRY> registry;
    Radix<Order::MEMBERSHIP> members;
    Radix<Order::STAFF> staff;
    Radix<Order::GROUP> groups;
    Radix<Order::REGULAR> regular;
    Radix<Order::CLIPPED> clipped;

    void bind(Score *owner) {
        score = owner;
        rows.store = score ? score->dom_pool() : nullptr;
        registry.bind(rows.store);
        members.bind(rows.store);
        staff.bind(rows.store);
        groups.bind(rows.store);
        regular.bind(rows.store);
        clipped.bind(rows.store);
    }

    void before_resize() {
        if (auto *tx = rows.recorder()) {
            tx->field(sequence, TxTable::SPANNER_HEADER);
            tx->field(count, TxTable::SPANNER_HEADER);
        }
    }

    Spanner *resolve(Index i) noexcept { return score->resolve(rows[i].id); }

    const Spanner *resolve(Index i) const noexcept { return static_cast<const Score *>(score)->resolve(rows[i].id); }

    Index first(SpannerId id) const {
        const Index i = members.lower_bound(rows, RadixKey{{handle(id), 0, 0, 0}});
        return i && rows[i].id == id ? i : 0;
    }

    template <typename Update>
    void for_members(SpannerId id, Update update) {
        for (Index i = first(id); i && rows[i].id == id; i = members.locate(rows, rows[i].key(Order::MEMBERSHIP)).after) update(i);
    }

    int clipped_stop(Index i, Index successor) const {
        const Occ &row = rows[i];
        if (!successor || !row.same_group(rows[successor]) || row.stop < rows[successor].x) return row.stop;
        auto *left = resolve(i);
        auto *right = resolve(successor);
        if (!left || !right || left->is_linked(right)) return row.stop;
        const auto stop = static_cast<loia::i64>(rows[successor].x) - 1;
        if (stop < loia::min_value<int>()) loia::panic("clipped spanner endpoint out of range");
        return static_cast<int>(stop);
    }

    void reclip(Index i, Index successor) {
        if (!i) return;
        int stop = clipped_stop(i, successor);
        if (rows[i].clipped == stop) return;
        clipped.erase(rows, i);
        rows.edit(i).clipped = stop;
        clipped.insert(rows, i);
    }

    void attach(Index i) {
        Occ &row = rows.edit(i);
        row.clipped = row.stop;
        if (row.grouped) {
            const auto n = groups.locate(rows, row.key(Order::GROUP));
            groups.insert(rows, i);
            if (n.before && row.same_group(rows[n.before])) reclip(n.before, i);
            row.clipped = clipped_stop(i, n.after);
        }
        clipped.insert(rows, i);
    }

    void detach(Index i) {
        const Occ &row = rows[i];
        clipped.erase(rows, i);
        if (row.grouped) {
            const auto n = groups.locate(rows, row.key(Order::GROUP));
            groups.erase(rows, i);
            if (n.before && row.same_group(rows[n.before])) reclip(n.before, n.after);
        }
    }

    void refresh_edges(Index i) {
        auto &row = rows.edit(i);
        if (!row.grouped) return;
        const auto n = groups.locate(rows, row.key(Order::GROUP));
        if (n.before && row.same_group(rows[n.before])) reclip(n.before, i);
        reclip(i, n.after);
    }

    void regroup(Index i, const Spanner &sp) {
        Occ &row = rows.edit(i);
        const auto *part = sp.part();
        const Word value = part ? part->id().to_uint64() : 0;
        if (row.staff != sp.staff_idx()) {
            staff.erase(rows, i);
            row.staff = sp.staff_idx();
            staff.insert(rows, i);
        }
        if (row.grouped == (part != nullptr) && row.part == value) {
            refresh_edges(i);
            return;
        }
        detach(i);
        row.part = value;
        row.grouped = part != nullptr;
        attach(i);
    }

    void erase(Index i) {
        before_resize();
        auto &row = rows.edit(i);
        detach(i);
        regular.erase(rows, i);
        staff.erase(rows, i);
        members.erase(rows, i);
        registry.erase(rows, i);
        if (row.prev) rows.edit(row.prev).next = row.next;
        if (row.next) rows.edit(row.next).prev = row.prev;
        rows.release(i);
        --count;
    }
};

SpannerMap::SpannerMap(Score *score) noexcept : data_(loia::make_box<Data>()) { data_->bind(score); }

SpannerMap::~SpannerMap() = default;
SpannerMap::SpannerMap(SpannerMap &&) noexcept = default;
SpannerMap &SpannerMap::operator=(SpannerMap &&) noexcept = default;

#ifndef NDEBUG
void SpannerMap::inspect_trees(loia::Vec<loia::u64> &out) const {
    const auto add = [&](auto... values) { (out.push_back(static_cast<loia::u64>(values)), ...); };
    const auto &d = *data_;
    add(d.sequence, d.count, d.rows.slots.size(), d.rows.free_head);
    for (const auto &r : d.rows.slots)
        add(r.id.id.slot, r.id.id.gen_type, r.sequence, r.part, r.staff, r.registered, r.x, r.start, r.stop, r.clipped, r.grouped, r.prev,
            r.next, r.free_next);
    const auto summary = [&](const auto &s) {
        add(s.first, s.last, s.free_next);
        if constexpr (requires { s.box.min_start; }) add(s.box.min_start, s.box.max_start, s.box.min_stop, s.box.max_stop);
    };
    const auto tree = [&](const auto &t) {
        add(t.root, t.forks.free_head, t.forks.slots.size(), t.leaves.free_head, t.leaves.slots.size());
        for (const auto &f : t.forks.slots) {
            summary(f);
            add(f.bit, f.child[0], f.child[1]);
        }
        for (const auto &l : t.leaves.slots) {
            summary(l);
            add(l.size);
            for (auto id : l.ids) add(id);
            if constexpr (requires { l.box.min_start; }) {
                for (auto x : l.starts) add(x);
                for (auto x : l.stops) add(x);
            }
        }
    };
    tree(d.registry);
    tree(d.members);
    tree(d.staff);
    tree(d.groups);
    tree(d.regular);
    tree(d.clipped);
}

#endif
void SpannerMap::clear() {
    if (data_->rows.recorder()) {
        while (data_->registry.root) data_->erase(data_->registry.summary(data_->registry.root).first);
        return;
    }
    Score *score = data_->score;
    Word sequence = data_->sequence;
    *data_ = Data{};
    data_->bind(score);
    data_->sequence = sequence;
}

loia::usize SpannerMap::size() const noexcept { return data_->count; }

loia::Optional<int> SpannerMap::registered_tick(SpannerId id) const noexcept {
    if (Index i = data_->first(id)) return data_->rows[i].registered;
    return loia::nullopt;
}

void SpannerMap::add_spanner(Spanner *s) {
    LOIA_DEBUG_ASSERT(s && s->dom_id());
    auto &d = *data_;
    if (d.sequence == loia::max_value<Word>()) loia::panic("spanner sequence exhausted");
    if (!d.score) d.bind(s->score());
    const SpannerId id{s->dom_id()};
    if (!d.score || d.score->resolve(id) != s) return;
    d.before_resize();
    const Index i = d.rows.allocate();
    Occ &row = d.rows.edit(i);
    row = Occ{};
    row.id = id;
    row.sequence = ++d.sequence;
    row.registered = row.x = s->tick().ticks();
    const int y = s->tick2().ticks();
    row.start = loia::min(row.x, y);
    row.stop = loia::max(row.x, y);
    row.staff = s->staff_idx();
    if (auto *part = s->part()) {
        row.part = part->id().to_uint64();
        row.grouped = true;
    }
    const auto n = d.registry.locate(d.rows, row.key(Order::REGISTRY));
    row.prev = n.before;
    row.next = n.after;
    if (row.prev) d.rows.edit(row.prev).next = i;
    if (row.next) d.rows.edit(row.next).prev = i;
    d.registry.insert(d.rows, i);
    d.members.insert(d.rows, i);
    d.staff.insert(d.rows, i);
    d.regular.insert(d.rows, i);
    d.attach(i);
    ++d.count;
}

bool SpannerMap::remove_spanner(Spanner *s) {
    if (!s || !s->dom_id()) return false;
    Index i = data_->first(SpannerId{s->dom_id()});
    if (!i) return false;
    data_->erase(i);
    return true;
}

void SpannerMap::retire(SpannerId id) {
    while (Index i = data_->first(id)) data_->erase(i);
}

void SpannerMap::replace_endpoints(SpannerId id) {
    auto &d = *data_;
    d.for_members(id, [&](Index i) {
        const auto *sp = d.resolve(i);
        if (!sp) return;
        const auto &previous = d.rows[i];
        const int x = sp->tick().ticks(), y = sp->tick2().ticks();
        const int start = loia::min(x, y), stop = loia::max(x, y);
        if (previous.x == x && previous.start == start && previous.stop == stop) return;
        auto &row = d.rows.edit(i);
        d.regular.erase(d.rows, i);
        d.clipped.erase(d.rows, i);
        row.x = x;
        row.start = start;
        row.stop = stop;
        row.clipped = stop;
        if (row.grouped) {
            const auto n = d.groups.locate(d.rows, row.key(Order::GROUP));
            if (n.before && row.same_group(d.rows[n.before])) d.reclip(n.before, i);
            row.clipped = d.clipped_stop(i, n.after);
        }
        d.regular.insert(d.rows, i);
        d.clipped.insert(d.rows, i);
    });
}

void SpannerMap::change_group_or_links(SpannerId id) {
    auto &d = *data_;
    d.for_members(id, [&](Index i) {
        if (const auto *sp = d.resolve(i)) d.regroup(i, *sp);
    });
}

void SpannerMap::change_staff_parts(loia::usize first, loia::usize last) {
    auto &d = *data_;
    Index i = d.staff.lower_bound(d.rows, RadixKey{{first, 0, 0, 0}});
    while (i && d.rows[i].staff <= last) {
        const Index next = d.staff.locate(d.rows, d.rows[i].key(Order::STAFF)).after;
        if (const auto *sp = d.resolve(i)) d.regroup(i, *sp);
        i = next;
    }
}

SpannerMap::Iterator::Iterator(SpannerMap *map, Index index) noexcept : map_(map), index_(index) { skip_dead(); }

void SpannerMap::Iterator::skip_dead() noexcept {
    while (index_ && !map_->data_->resolve(index_)) index_ = map_->data_->rows[index_].next;
}

SpannerMap::Iterator::value_type SpannerMap::Iterator::operator*() const noexcept {
    return {map_->data_->rows[index_].registered, map_->data_->resolve(index_)};
}

SpannerMap::Iterator &SpannerMap::Iterator::operator++() noexcept {
    index_ = map_->data_->rows[index_].next;
    skip_dead();
    return *this;
}

SpannerMap::ConstIterator::ConstIterator(const SpannerMap *map, Index index) noexcept : map_(map), index_(index) { skip_dead(); }

void SpannerMap::ConstIterator::skip_dead() noexcept {
    const Data &d = *map_->data_;
    while (index_ && !d.resolve(index_)) index_ = d.rows[index_].next;
}

SpannerMap::ConstIterator::value_type SpannerMap::ConstIterator::operator*() const noexcept {
    const Data &d = *map_->data_;
    return {d.rows[index_].registered, d.resolve(index_)};
}

SpannerMap::ConstIterator &SpannerMap::ConstIterator::operator++() noexcept {
    index_ = map_->data_->rows[index_].next;
    skip_dead();
    return *this;
}

SpannerMap::Iterator SpannerMap::begin() noexcept {
    const auto &tree = data_->registry;
    return {this, tree.root ? tree.summary(tree.root).first : 0};
}

SpannerMap::ConstIterator SpannerMap::begin() const noexcept {
    const auto &tree = data_->registry;
    return {this, tree.root ? tree.summary(tree.root).first : 0};
}

SpannerMap::Iterator SpannerMap::MapView::lower_bound(int tick) const noexcept {
    if (!owner) return {};
    const auto &d = *owner->data_;
    return {owner, d.registry.lower_bound(d.rows, RadixKey{{0, 0, bias(tick), 0}})};
}

SpannerMap::Iterator SpannerMap::MapView::upper_bound(int tick) const noexcept {
    return tick == loia::max_value<int>() ? end() : lower_bound(tick + 1);
}

SpannerMap::Iterator SpannerMap::MapView::find(int tick) const noexcept {
    auto it = lower_bound(tick);
    return it != end() && it->first == tick ? it : end();
}

SpannerMap::ConstIterator SpannerMap::ConstMapView::lower_bound(int tick) const noexcept {
    if (!owner) return {};
    const auto &d = *owner->data_;
    return {owner, d.registry.lower_bound(d.rows, RadixKey{{0, 0, bias(tick), 0}})};
}

SpannerMap::ConstIterator SpannerMap::ConstMapView::upper_bound(int tick) const noexcept {
    return tick == loia::max_value<int>() ? end() : lower_bound(tick + 1);
}

SpannerMap::ConstIterator SpannerMap::ConstMapView::find(int tick) const noexcept {
    auto it = lower_bound(tick);
    return it != end() && it->first == tick ? it : end();
}

void SpannerMap::query(int start, int stop, bool contained, bool clipped, loia::FnRef<void(const Interval &)> emit) {
    Data &d = *data_;
    const auto visit = [&](int s, int e, Index i) {
        if (Spanner *sp = d.resolve(i)) {
            // The convenience constructor would normalize a clipped [100,99].
            Interval result;
            result.start = s;
            result.stop = e;
            result.value = sp;
            emit(result);
        }
    };
    if (clipped)
        d.clipped.visit(d.clipped.root, start, stop, contained, false, visit);
    else
        d.regular.visit(d.regular.root, start, stop, contained, false, visit);
}

void SpannerMap::query(int start, int stop, bool contained, bool clipped, loia::FnRef<void(const ConstInterval &)> emit) const {
    const Data &d = *data_;
    const auto visit = [&](int s, int e, Index i) {
        if (const Spanner *sp = d.resolve(i)) {
            // The convenience constructor would normalize a clipped [100,99].
            ConstInterval result;
            result.start = s;
            result.stop = e;
            result.value = sp;
            emit(result);
        }
    };
    if (clipped)
        d.clipped.visit(d.clipped.root, start, stop, contained, false, visit);
    else
        d.regular.visit(d.regular.root, start, stop, contained, false, visit);
}

SpannerMap::IntervalList SpannerMap::find_contained(int start, int stop, bool clipped) {
    IntervalList result;
    for_each_contained(start, stop, [&](const Interval &iv) { result.push_back(iv); }, clipped);
    return result;
}

SpannerMap::ConstIntervalList SpannerMap::find_contained(int start, int stop, bool clipped) const {
    ConstIntervalList result;
    for_each_contained(start, stop, [&](const ConstInterval &iv) { result.push_back(iv); }, clipped);
    return result;
}

SpannerMap::IntervalList SpannerMap::find_overlapping(int start, int stop, bool clipped) {
    IntervalList result;
    for_each_overlapping(start, stop, [&](const Interval &iv) { result.push_back(iv); }, clipped);
    return result;
}

SpannerMap::ConstIntervalList SpannerMap::find_overlapping(int start, int stop, bool clipped) const {
    ConstIntervalList result;
    for_each_overlapping(start, stop, [&](const ConstInterval &iv) { result.push_back(iv); }, clipped);
    return result;
}

#ifndef NDEBUG
void SpannerMap::dump() const {
    for (auto [tick, sp] : *this) LOGD("   %5d: %s %p", tick, sp->type_name(), sp);
}
#endif
} // namespace engrave::score
