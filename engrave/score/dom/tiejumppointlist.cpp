module;
#include <loia/macros/assert.h>

#include "engrave/base/macros/global.h"

module engrave.score.dom;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.editing;

/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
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

using namespace engrave::score;

//---------------------------------------------------------
//   TieJumpPoint
//---------------------------------------------------------

TieJumpPoint::TieJumpPoint(Note *note, bool active, int idx, bool following_note)
    : note_(note ? NoteId{note->dom_id()} : NoteId{}), score_(note ? note->score() : nullptr), active_(active),
      following_note_(following_note) {
    LOIA_DEBUG_ASSERT(!note || !note->dom_id().is_null());
    id_ = "jumpPoint" + engrave::base::text_ops::number(idx);
}

Note *TieJumpPoint::note() const {
    if (note_.is_null()) return nullptr;
    Score *sc = jump_point_list_ ? jump_point_list_->owner_score() : score_;
    return sc ? sc->resolve(note_) : nullptr;
}

Tie *TieJumpPoint::end_tie() const {
    Note *n = note();
    return n ? n->tie_back() : nullptr;
}

void TieJumpPoint::set_active(bool v) {
    if (jump_point_list_) jump_point_list_->note()->before_write();
    active_ = v;
}

void TieJumpPoint::change_active(bool v) {
    Note *n = note();
    Score *score = n ? n->score() : nullptr;
    if (!score || active_ == v) {
        return;
    }
    apply_change_tie_jump_point_active(jump_point_list_, id_, v);
}

//---------------------------------------------------------
//   TieJumpPointList
//---------------------------------------------------------

TieJumpPoint *TieJumpPointList::add(Note *target, bool active, int index, bool following) {
    auto item = loia::make_box<TieJumpPoint>(target, active, index, following);
    note_->before_write();
    record_repeat_write(*note_);
    item->set_jump_point_list(this);
    item->serial_ = issue_entry_serial();
    jump_points_.push_back(loia::move(item));
    auto *point = jump_points_.back().get();
    if (active && target && target->tie_back()) target->tie_back()->set_jump_point(point);
    return point;
}

void TieJumpPointList::clear() {
    if (jump_points_.empty()) return;
    note_->before_write();
    record_repeat_write(*note_);
    for (const auto &jump_point : jump_points_) {
        Tie *end_tie = jump_point->end_tie();
        if (!end_tie || end_tie->jump_point() != jump_point.get()) {
            continue;
        }
        end_tie->set_jump_point(nullptr);
    }
    jump_points_.clear();
}

Tie *TieJumpPointList::start_tie() const { return note_ ? note_->tie_for() : nullptr; }

Score *TieJumpPointList::owner_score() const { return note_ ? note_->score() : nullptr; }

TieJumpPoint *TieJumpPointList::find_jump_point(const loia::String &id) {
    for (auto &jump_point : jump_points_) {
        if (jump_point->id() != id) {
            continue;
        }

        return jump_point.get();
    }
    return nullptr;
}

void TieJumpPointList::toggle_jump_point(const loia::String &id) {
    TieJumpPoint *end = find_jump_point(id);

    if (!end) {
        LOGE() << "No partial tie end point found with id: " << id;
        return;
    }

    Score *score = end->note() ? end->note()->score() : nullptr;
    if (!score) {
        return;
    }

    score->mutation_session()->begin();
    const bool checked = end->active();
    if (checked) {
        remove_tie_from_score(end);
    } else {
        add_tie_to_score(end);
    }
    score->mutation_session()->end();
}

void TieJumpPointList::add_tie_to_score(TieJumpPoint *jump_point) {
    Note *note = jump_point->note();
    Score *score = note ? note->score() : nullptr;
    Tie *tie = start_tie();
    if (!tie || !score) {
        return;
    }

    if (jump_point->following_note()) {
        // Remove partial tie and add full tie
        if (!tie->is_partial_tie() || !to_partial_tie(tie)->is_outgoing()) {
            return;
        }
        jump_point->change_active(true);
        Tie::change_tie_type(tie, note);
        return;
    }

    jump_point->change_active(true);

    // Check if there is already a tie.  If so, add partial tie info to it
    Tie *tie_back = note->tie_back();
    if (tie_back && !tie_back->is_partial_tie()) {
        tie_back->set_jump_point(jump_point);
        return;
    }
    // Otherwise create incoming partial tie on note
    PartialTie *pt = Factory::create_partial_tie(note);
    pt->set_end_note(note);
    pt->set_jump_point(jump_point);
    score->add_element_linked(pt);
}

void TieJumpPointList::remove_tie_from_score(TieJumpPoint *jump_point) {
    Note *note = jump_point->note();
    Score *score = note ? note->score() : nullptr;
    Tie *tie = start_tie();
    if (!tie || !score) {
        return;
    }

    if (jump_point->following_note()) {
        // Remove full tie and add partial tie
        if (tie->is_partial_tie()) {
            return;
        }
        jump_point->change_active(false);

        Tie::change_tie_type(tie);
        return;
    }

    jump_point->change_active(false);

    // Check if there is a full tie. If so, remove partial tie info from it
    Tie *tie_back = note->tie_back();
    if (tie_back && !tie_back->is_partial_tie()) {
        tie_back->set_jump_point(nullptr);
        return;
    }
    // Otherwise remove incoming partial tie on note
    PartialTie *pt = note->incoming_partial_tie();
    if (!pt) {
        return;
    }
    score->remove_element_linked(pt);
}
