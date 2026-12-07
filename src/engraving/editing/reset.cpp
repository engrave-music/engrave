/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

#include "reset.h"

#include <loia/array.h>
#include <loia/btree.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "../dom/engravingitem.h"
#include "../dom/layoutbreak.h"
#include "../dom/masterscore.h"
#include "../dom/measure.h"
#include "../dom/parenthesis.h"
#include "../dom/score.h"
#include "../dom/segment.h"
#include "../dom/spacer.h"
#include "../dom/spanner.h"
#include "../infrastructure/domchildren.h"
#include "../rendering/score/layoutdatastore.h"
#include "editsystemlocks.h"
#include "global/containers.h"
#include "log.h"

using namespace mu;
using namespace muse;
using namespace mu::engraving;

static void reset_element_position(EngravingItem *e) {
    if (e->generated() || !source_object(*e)) {
        return;
    }

    e->reset_property_linked(Pid::AUTOPLACE);
    e->reset_property_linked(Pid::OFFSET);
    e->reset_property_linked(Pid::LEADING_SPACE);
    if (e->is_spanner()) {
        e->reset_property_linked(Pid::OFFSET2);
    }
    // Generic parentheses are owned source children outside handle membership.
    for (auto *child : loia::Array{e->left_paren(), e->right_paren()}) {
        if (!child || child->generated()) continue;
        for (const auto pid : loia::Array{Pid::AUTOPLACE, Pid::OFFSET}) {
            if (child->get_property(pid) == child->property_default(pid) && child->property_flags(pid) != PropertyFlags::UNSTYLED) continue;
            e->notify_property_change(pid);
            child->reset_property_linked(pid);
        }
    }
}

static void reset_child_positions(Score &score) {
    loia::BTreeSet<EngravingItem *> owners;
    const auto collect = [&](auto &&self, EngravingItem &item) -> void {
        if (!source_object(item)) return;
        if (authored_override_table(&item)) owners.insert(&item);
        for_each_owned_item_child(item, [&](EngravingItem *child) {
            if (child) self(self, *child);
        });
        if (item.is_chord_rest()) {
            if (auto *beam = to_chord_rest(&item)->authored_beam()) self(self, *beam);
        }
        if (item.is_note()) {
            for (auto *spanner : to_note(&item)->spanner_for()) {
                if (spanner && spanner->anchor() == Spanner::Anchor::NOTE) self(self, *spanner);
            }
        }
    };
    for (auto *spanner : score.spanner_list()) {
        if (spanner) collect(collect, *spanner);
    }
    for (auto *base = score.first(); base; base = base->next()) {
        collect(collect, *base);
    }
    for (auto *child : score.owned_children()) {
        if (child && child->is_engraving_item()) collect(collect, *to_engraving_item(child));
    }
    for (auto *owner : owners) {
        auto &table = *authored_override_table(owner);
        loia::Vec<loia::Pair<AuthoredChildKey, Pid>> positions;
        for (const auto &entry : table.entries) {
            if (entry.child.role == AuthoredChildRole::BEAM_FRAGMENT) continue;
            const auto pid = entry.pid;
            if (pid == Pid::AUTOPLACE || pid == Pid::OFFSET || pid == Pid::OFFSET2 || pid == Pid::LEADING_SPACE || pid == Pid::SLUR_UOFF1 ||
                pid == Pid::SLUR_UOFF2 || pid == Pid::SLUR_UOFF3 || pid == Pid::SLUR_UOFF4 || pid == Pid::BEND_VERTEX_OFF)
                positions.push_back({entry.child, pid});
        }
        for (auto [key, pid] : positions) {
            if (note_change(owner)) owner->master_score()->cmd_state().changes.changed_property_id_set.insert(pid);
            reset_child_override(*owner, key, pid);
        }
        if (positions.empty()) continue;
        owner->trigger_layout();
        if (auto *store = score.layout_data_store()) store->erase(*owner);
    }
}

void Reset::reset_all_positions(Score *score) {
    score->scan_elements(reset_element_position);
    reset_child_positions(*score);
}
