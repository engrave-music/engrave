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

Spanner *SpannerMap::resolve_spanner(const Score *score, SpannerId id) noexcept { return score ? score->resolve(id) : nullptr; }

SpannerMap::IntervalList SpannerMap::resolve_intervals(const IdIntervalList &ids) const {
    IntervalList results;
    results.reserve(ids.size());
    for (const IdInterval &iv : ids) {
        if (Spanner *sp = resolve_spanner(score_, iv.value)) {
            Interval resolved;
            resolved.start = iv.start;
            resolved.stop = iv.stop;
            resolved.value = sp;
            results.push_back(resolved);
        }
    }
    return results;
}

//---------------------------------------------------------
//   update
//   updates the internal lookup tree, not the map itself
//---------------------------------------------------------

void SpannerMap::publish_index() {
    if (!dirty_) return;
    IdIntervalList regular_intervals;
    IdIntervalList collision_free_intervals;

    collect_intervals(regular_intervals, collision_free_intervals);

    index_.build(loia::move(regular_intervals));
    collision_free_index_.build(loia::move(collision_free_intervals));
    dirty_ = false;
}

//---------------------------------------------------------
//   findContained
//---------------------------------------------------------

SpannerMap::IntervalList SpannerMap::find_contained(int start, int stop, bool exclude_collisions) const {
    LOIA_DEBUG_ASSERT(!dirty_);
    IdIntervalList ids;
    (exclude_collisions ? collision_free_index_ : index_).find_contained(start, stop, ids);
    return resolve_intervals(ids);
}

//---------------------------------------------------------
//   findOverlapping
//---------------------------------------------------------

SpannerMap::IntervalList SpannerMap::find_overlapping(int start, int stop, bool exclude_collisions) const {
    LOIA_DEBUG_ASSERT(!dirty_);
    IntervalList results;
    for_each_overlapping(start, stop, [&](const Interval &iv) { results.push_back(iv); }, exclude_collisions);
    return results;
}

void SpannerMap::collect_intervals(IdIntervalList &regular_intervals, IdIntervalList &collision_free_intervals) const {
    struct GroupEntry {
        ID part;
        ElementType type;
        loia::usize ordinal;
        Spanner *spanner;
    };

    loia::Vec<GroupEntry> groups;
    groups.reserve(map_.size());
    regular_intervals.reserve(map_.size());
    collision_free_intervals.reserve(map_.size());
    for (const auto &pair : map_) {
        auto *sp = resolve_spanner(score_, pair.second);
        if (!sp) continue;
        regular_intervals.emplace_back(sp->tick().ticks(), sp->tick2().ticks(), pair.second);
        if (const auto *part = sp->part()) {
            groups.push_back({part->id(), sp->type(), regular_intervals.size() - 1, sp});
        } else {
            collision_free_intervals.push_back(regular_intervals.back());
        }
    }
    // Preserve multimap traversal order within each part/type, including equal ticks.
    loia::sort(groups.begin(), groups.end(), [](const GroupEntry &a, const GroupEntry &b) noexcept {
        if (a.part != b.part) return a.part < b.part;
        if (a.type != b.type) return a.type < b.type;
        return a.ordinal < b.ordinal;
    });
    const GroupEntry *prev = nullptr;
    for (const auto &entry : groups) {
        if (prev && prev->part == entry.part && prev->type == entry.type) {
            auto &last = collision_free_intervals.back();
            const int tick = entry.spanner->tick().ticks();
            if (last.stop >= tick && !prev->spanner->is_linked(entry.spanner)) last.stop = tick - 1;
        }
        collision_free_intervals.push_back(regular_intervals[entry.ordinal]);
        prev = &entry;
    }
}

//---------------------------------------------------------
//   addSpanner
//---------------------------------------------------------

void SpannerMap::index_member(SpannerId id, int tick) {
    auto &member = members_[id];
    if (member.count++ == 0 || tick < member.first_tick) member.first_tick = tick;
}

void SpannerMap::add_spanner(Spanner *s) {
    LOIA_DEBUG_ASSERT(s != nullptr && !s->dom_id().is_null());
    if (!score_) {
        score_ = s->score();
    }
    const SpannerId id{s->dom_id()};
    const int tick = s->tick().ticks();
    map_.emplace(tick, id);
    index_member(id, tick);
    update();
}

//---------------------------------------------------------
//   removeSpanner
//---------------------------------------------------------

bool SpannerMap::remove_spanner(Spanner *s) {
    if (!s || s->dom_id().is_null()) {
        return false;
    }
    const SpannerId target{s->dom_id()};
    const auto member = members_.find(target);
    if (member != members_.end()) {
        const int tick = member->second.first_tick;
        for (auto i = map_.lower_bound(tick); i != map_.end() && i->first == tick; ++i) {
            if (i->second != target) continue;
            auto next = map_.erase(i);
            if (--member->second.count == 0) {
                members_.erase(target);
            } else {
                // A multimap can hold another occurrence, including at a later tick.
                while (next != map_.end() && next->second != target) ++next;
                LOIA_DEBUG_ASSERT(next != map_.end());
                member->second.first_tick = next->first;
            }
            update();
            return true;
        }
    }
    LOGD("%s (%p) not found", s->type_name(), s);
    return false;
}

#ifndef NDEBUG
//---------------------------------------------------------
//   dump
//---------------------------------------------------------

void SpannerMap::dump() const {
    LOGD("SpannerMap::dump");
    for (auto i = map_.cbegin(); i != map_.cend(); ++i) {
        Spanner *sp = resolve_spanner(score_, i->second);
        LOGD("   %5d: %s %p", i->first, sp ? sp->type_name() : "<dead>", sp);
    }
}

#endif
} // namespace engrave::score
