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

#include <cstddef>
#include <iterator>

#include <loia/btree.h>
#include <loia/utility.h>

#include "dom/domid.h"
#include "dom/flat_interval_index.h"

namespace mu::engraving {
struct Score;
struct Spanner;

//---------------------------------------------------------
//   SpannerMap
//---------------------------------------------------------

struct SpannerMap {
    using StorageMap = loia::BTreeMultiMap<int, SpannerId>;
    using Interval = FlatInterval<Spanner *>;
    using IntervalList = FlatIntervalIndex<Spanner *>::IntervalList;
    using IdInterval = FlatInterval<SpannerId>;
    using IdIntervalList = FlatIntervalIndex<SpannerId>::IntervalList;

    struct ConstIterator {
        using iterator_category = std::forward_iterator_tag;
        using value_type = loia::Pair<int, Spanner *>;
        using difference_type = std::ptrdiff_t;
        using reference = value_type;

        struct ArrowProxy {
            value_type value;

            const value_type *operator->() const noexcept { return &value; }
        };

        using pointer = ArrowProxy;

        ConstIterator() noexcept = default;

        ConstIterator(StorageMap::const_iterator it, StorageMap::const_iterator end, const Score *score) noexcept
            : it_(it), end_(end), score_(score) {
            skip_dead();
        }

        value_type operator*() const noexcept { return {it_->first, resolve_spanner(score_, it_->second)}; }

        ArrowProxy operator->() const noexcept { return ArrowProxy{**this}; }

        ConstIterator &operator++() noexcept {
            ++it_;
            skip_dead();
            return *this;
        }

        ConstIterator operator++(int) noexcept {
            ConstIterator prev = *this;
            ++*this;
            return prev;
        }

        bool operator==(const ConstIterator &other) const noexcept { return it_ == other.it_; }

    private:
        void skip_dead() noexcept {
            while (it_ != end_ && !resolve_spanner(score_, it_->second)) {
                ++it_;
            }
        }

        StorageMap::const_iterator it_{};
        StorageMap::const_iterator end_{};
        const Score *score_ = nullptr;
    };

    struct MapView {
        const StorageMap *storage = nullptr;
        const Score *score = nullptr;

        ConstIterator begin() const noexcept {
            return storage ? ConstIterator(storage->cbegin(), storage->cend(), score) : ConstIterator{};
        }

        ConstIterator end() const noexcept { return storage ? ConstIterator(storage->cend(), storage->cend(), score) : ConstIterator{}; }

        ConstIterator cbegin() const noexcept { return begin(); }

        ConstIterator cend() const noexcept { return end(); }

        ConstIterator find(int tick) const noexcept {
            if (!storage) return {};
            auto it = storage->find(tick);
            while (it != storage->cend() && it->first == tick && !resolve_spanner(score, it->second)) {
                ++it;
            }
            if (it == storage->cend() || it->first != tick) {
                return end();
            }
            return ConstIterator(it, storage->cend(), score);
        }

        ConstIterator lower_bound(int tick) const noexcept {
            return storage ? ConstIterator(storage->lower_bound(tick), storage->cend(), score) : ConstIterator{};
        }

        ConstIterator upper_bound(int tick) const noexcept {
            return storage ? ConstIterator(storage->upper_bound(tick), storage->cend(), score) : ConstIterator{};
        }

        size_t size() const noexcept { return storage ? storage->size() : 0; }

        bool empty() const noexcept { return !storage || storage->empty(); }
    };

    using Map = MapView;

    explicit SpannerMap(const Score *score = nullptr) noexcept : score_(score) {}

    const IntervalList &find_contained(int start, int stop, bool exclude_collisions = false) const;
    const IntervalList &find_overlapping(int start, int stop, bool exclude_collisions = false) const;

    MapView map() const noexcept { return MapView{&map_, score_}; }

    const StorageMap &id_map() const noexcept { return map_; }

    void collect_intervals(IdIntervalList &regular_intervals, IdIntervalList &collision_free_intervals) const;

    ConstIterator begin() const noexcept { return map().begin(); }

    ConstIterator end() const noexcept { return map().end(); }

    ConstIterator cbegin() const noexcept { return map().cbegin(); }

    ConstIterator cend() const noexcept { return map().cend(); }

    bool empty() const noexcept { return map_.empty(); }

    size_t size() const noexcept { return map_.size(); }

    void add_spanner(Spanner *s);
    bool remove_spanner(Spanner *s);

    void clear() {
        map_.clear();
        index_.clear();
        collision_free_index_.clear();
        id_results_.clear();
        results_.clear();
        dirty_ = true;
    }

    void update() const;

    void set_dirty() const noexcept { dirty_ = true; } // must be called if a spanner changes start/length
#ifndef NDEBUG
    void dump() const;
#endif

private:
    friend struct CheckpointAccess;
    static Spanner *resolve_spanner(const Score *score, SpannerId id) noexcept;
    void populate_results() const;

    const Score *score_ = nullptr;
    StorageMap map_;
    mutable bool dirty_ = true;
    mutable FlatIntervalIndex<SpannerId> index_;
    mutable FlatIntervalIndex<SpannerId> collision_free_index_;
    mutable IdIntervalList id_results_;
    mutable IntervalList results_;
};
} // namespace mu::engraving
