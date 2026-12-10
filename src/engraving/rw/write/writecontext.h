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

#include <loia/btree.h>
#include <loia/hash_map.h>
#include <loia/optional.h>
#include <loia/string.h>
#include <loia/types.h>

#include "containers.h"
#include "engraving/dom/score.h"
#include "engraving/types/constants.h"

namespace mu::engraving::write {
struct Write470Plan;

struct WriteRange {
    MeasureBase *start_measure = nullptr;
    MeasureBase *end_measure = nullptr;
    staff_idx_t start_staff_idx = muse::nidx;
    staff_idx_t end_staff_idx = muse::nidx;

    inline bool operator==(const WriteRange &r) const noexcept {
        return start_measure == r.start_measure && end_measure == r.end_measure && start_staff_idx == r.start_staff_idx &&
               end_staff_idx == r.end_staff_idx;
    }
};

struct WriteContext {

    inline WriteContext(const Score *s, bool clipboard_mode = false) : score_(s), clipboardmode_value(clipboard_mode) {}

    int msc_version = Constants::msc_version;
    const Write470Plan *plan_470 = nullptr;

    inline bool is_470() const noexcept { return msc_version == 470; }

    EID first_emitted_spanner_link(loia::u32 link_group_id, ElementType type, EID eid);

    loia::HashSet<const Segment *> written_segments;
    const loia::BTreeMap<loia::String, loia::String> *metadata_override = nullptr;

    EngravingConfiguration *configuration() const;

    inline Fraction cur_tick() const { return cur_tick_value; }

    inline void set_cur_tick(const Fraction &v) { cur_tick_value = v; }

    inline void inc_cur_tick(const Fraction &v) { cur_tick_value += v; }

    inline Fraction tick_diff() const { return tick_diff_value; }

    inline void set_tick_diff(const Fraction &v) { tick_diff_value = v; }

    inline track_idx_t cur_track() const { return cur_track_value; }

    inline void set_cur_track(track_idx_t v) { cur_track_value = v; }

    inline int track_diff() const { return track_diff_value; }

    inline void set_track_diff(int v) { track_diff_value = v; }

    inline bool clipboardmode() const { return clipboardmode_value; }

    // For a standalone excerpt, resolve link groups to the first member that
    // this writer actually emits, never to an absent master-score element.
    inline void set_standalone(bool value) { standalone_value = value; }

    inline bool standalone() const { return standalone_value; }

    inline EID standalone_link(loia::u32 group_id, EID current) { return standalone_links.try_emplace(group_id, current).first->second; }

    inline void set_inline_style(bool value) { inline_style_value = value; }

    inline bool inline_style() const { return inline_style_value; }

    inline void set_inline_excerpts(bool value) { inline_excerpts_value = value; }

    inline bool inline_excerpts() const { return inline_excerpts_value; }

    inline void set_transaction_snapshot(bool value) { transaction_snapshot_value = value; }

    inline bool transaction_snapshot() const { return transaction_snapshot_value; }

    inline bool should_write_range() const { return range_value.has_value(); }

    inline const loia::Optional<WriteRange> &range() const { return range_value; }

    inline void set_range(const WriteRange &v) { range_value = v; }

    inline bool operator==(const WriteContext &c) const {
        return cur_tick_value == c.cur_tick_value && tick_diff_value == c.tick_diff_value && cur_track_value == c.cur_track_value &&
               track_diff_value == c.track_diff_value && clipboardmode_value == c.clipboardmode_value &&
               standalone_value == c.standalone_value && inline_style_value == c.inline_style_value &&
               inline_excerpts_value == c.inline_excerpts_value && transaction_snapshot_value == c.transaction_snapshot_value &&
               msc_version == c.msc_version && plan_470 == c.plan_470 && spanner_links == c.spanner_links &&
               standalone_links == c.standalone_links && written_segments == c.written_segments &&
               metadata_override == c.metadata_override && range_value == c.range_value;
    }

private:

    const Score *score_ = nullptr;

    Fraction cur_tick_value{0, 1}; // used to optimize output
    Fraction tick_diff_value{0, 1};
    track_idx_t cur_track_value = muse::nidx;
    int track_diff_value{0}; // saved track is curTrack-trackDiff

    bool clipboardmode_value{false}; // used to modify write() behaviour
    bool standalone_value{false};
    bool inline_style_value{false};
    bool inline_excerpts_value{false};
    bool transaction_snapshot_value{false};
    loia::HashMap<loia::Pair<loia::u32, ElementType>, EID> spanner_links;
    loia::HashMap<loia::u32, EID> standalone_links;

    loia::Optional<WriteRange> range_value;
};
} // namespace mu::engraving::write
