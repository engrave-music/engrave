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

#pragma once

#include <loia/string.h>
#include <loia/types.h>
#include <loia/vec.h>

#include "domid.h"

namespace mu::engraving {
struct Note;
struct Score;
struct Tie;
struct TieJumpPointList;

// Items of TieJumpPointList
// Stores information about an endpoint
struct TieJumpPoint {
    TieJumpPoint(Note *note, bool active, int idx, bool following_note);

    inline TieJumpPoint() {}

    Note *note() const;

    inline NoteId note_id() const noexcept { return note_; }

    Tie *end_tie() const;

    inline bool following_note() const { return following_note_; }

    inline const loia::String &id() const { return id_; }

    inline bool active() const { return active_; }

    inline void set_active(bool v) { active_ = v; }

    void change_active(bool v);

    // Stores the list that this end point belongs to. This is needed to find the start tie from an endpoint
    inline void set_jump_point_list(TieJumpPointList *jump_point_list) { jump_point_list_ = jump_point_list; }

    inline TieJumpPointList *jump_point_list() { return jump_point_list_; }

private:
    NoteId note_{};
    Score *score_ = nullptr;
    bool active_ = false;
    loia::String id_;
    TieJumpPointList *jump_point_list_ = nullptr;
    bool following_note_ = false;
};

// Created & deleted by Note
// Manages adding and removing ties from endpoints
struct TieJumpPointList {
    inline TieJumpPointList(Note *note) : note_(note) {}

    ~TieJumpPointList();

    inline Note *note() const noexcept { return note_; }

    inline void set_note(Note *note) noexcept { note_ = note; }

    inline void copy_from_for_checkpoint(const TieJumpPointList &other, Note *owner) {
        note_ = owner;
        jump_points_.reserve(other.jump_points_.size());
        for (const TieJumpPoint *jp : other.jump_points_) {
            auto *copy = new TieJumpPoint(*jp);
            copy->set_jump_point_list(this);
            jump_points_.push_back(copy);
        }
    }

    inline void rebind_owner(Note *owner) noexcept {
        note_ = owner;
        for (TieJumpPoint *jp : jump_points_) {
            jp->set_jump_point_list(this);
        }
    }

    void add(TieJumpPoint *item);
    void clear();

    inline loia::usize size() const { return jump_points_.size(); }

    inline bool empty() const { return jump_points_.empty(); }

    Tie *start_tie() const;
    Score *owner_score() const;

    TieJumpPoint *find_jump_point(const loia::String &id);
    void toggle_jump_point(const loia::String &id);

    void add_tie_to_score(TieJumpPoint *jump_point);
    void remove_tie_from_score(TieJumpPoint *jump_point);

    inline loia::Vec<TieJumpPoint *>::iterator begin() { return jump_points_.begin(); }

    inline loia::Vec<TieJumpPoint *>::const_iterator begin() const { return jump_points_.begin(); }

    inline loia::Vec<TieJumpPoint *>::iterator end() { return jump_points_.end(); }

    inline loia::Vec<TieJumpPoint *>::const_iterator end() const { return jump_points_.end(); }

private:
    loia::Vec<TieJumpPoint *> jump_points_;
    Note *note_ = nullptr;
};
} // namespace mu::engraving
