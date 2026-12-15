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

void SpannerMap::update() {
    IdIntervalList regular_intervals;
    IdIntervalList collision_free_intervals;

    collect_intervals(regular_intervals, collision_free_intervals);

    index_.build(loia::move(regular_intervals));
    collision_free_index_.build(loia::move(collision_free_intervals));
}

//---------------------------------------------------------
//   findContained
//---------------------------------------------------------

SpannerMap::IntervalList SpannerMap::find_contained(int start, int stop, bool exclude_collisions) const {
    IdIntervalList ids;
    (exclude_collisions ? collision_free_index_ : index_).find_contained(start, stop, ids);
    return resolve_intervals(ids);
}

//---------------------------------------------------------
//   findOverlapping
//---------------------------------------------------------

SpannerMap::IntervalList SpannerMap::find_overlapping(int start, int stop, bool exclude_collisions) const {
    IdIntervalList ids;
    (exclude_collisions ? collision_free_index_ : index_).find_overlapping(start, stop, ids);
    return resolve_intervals(ids);
}

void SpannerMap::collect_intervals(IdIntervalList &regular_intervals, IdIntervalList &collision_free_intervals) const {
    using IntervalsByType = loia::BTreeMap<ElementType, IdIntervalList>;
    using IntervalsByPart = loia::BTreeMap<ID, IntervalsByType>;

    IntervalsByPart intervals_by_part;

    //!Note Because of the current UX of spanners adjustments spanners collision is a regular thing,
    //!     so we have to manage those cases when two similar spanners (e.g. Pedal line) are overlapping
    //!     with each other.
    constexpr int colliding_spanners_padding = 1;

    for (const auto &pair : map_) {
        Spanner *spanner = resolve_spanner(score_, pair.second);
        if (!spanner) {
            continue;
        }

        int new_spanner_start_tick = spanner->tick().ticks();
        int new_spanner_end_tick = spanner->tick2().ticks();

        // Registration can precede staff assignment during import or editing.
        const Part *part = spanner->part();
        if (!part) {
            regular_intervals.emplace_back(new_spanner_start_tick, new_spanner_end_tick, pair.second);
            collision_free_intervals.emplace_back(new_spanner_start_tick, new_spanner_end_tick, pair.second);
            continue;
        }
        IntervalsByType &intervals_by_type = intervals_by_part[part->id()];
        IdIntervalList &interval_list = intervals_by_type[spanner->type()];

        if (!interval_list.empty()) {
            auto &last_interval = interval_list.back();
            if (last_interval.stop >= new_spanner_start_tick) {
                Spanner *last_spanner = resolve_spanner(score_, last_interval.value);
                if (!last_spanner || !last_spanner->is_linked(spanner)) {
                    last_interval.stop = new_spanner_start_tick - colliding_spanners_padding;
                }
            }
        }

        interval_list.emplace_back(new_spanner_start_tick, new_spanner_end_tick, pair.second);

        regular_intervals.emplace_back(new_spanner_start_tick, new_spanner_end_tick, pair.second);
    }

    for (const auto &pair : intervals_by_part) {
        for (const auto &intervals : pair.second) {
            collision_free_intervals.append_range(intervals.second.as_span());
        }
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
