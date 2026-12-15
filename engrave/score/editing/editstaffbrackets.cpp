module;
#include <loia/macros/assert.h>

#include "engrave/base/macros/global.h"

module engrave.score.editing;

import loia;
import engrave.base;
import engrave.draw;
import engrave.score.types;
import engrave.score.dom;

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

void EditStaffBrackets::add_bracket_tracked(Score *score, Staff *staff, loia::usize level, BracketType type, loia::usize span) {
    staff_idx_t start_staff_idx = staff->idx();
    staff_idx_t tot_staves = score->nstaves();

    // Make sure this brackets won't overlap with others sharing same column.
    // If overlaps are found, move the other brackets outwards (i.e. increase column).
    for (staff_idx_t staff_idx = start_staff_idx; staff_idx < start_staff_idx + span && staff_idx < tot_staves; ++staff_idx) {
        const auto &score_brackets = score->mut_bracket_ids(staff_idx);

        bool collision = false;
        for (BracketItemId b_id : score_brackets) {
            BracketItem *b = score->resolve(b_id);
            if (b && b->bracket_type() != BracketType::NO_BRACKET && b->bracket_type() != BracketType::GROUP && b->column() == level) {
                collision = true;
                break;
            }
        }

        if (!collision) {
            continue;
        }

        for (int i = static_cast<int>(score_brackets.size()) - 1; i >= static_cast<int>(level); --i) {
            if (i >= static_cast<int>(score_brackets.size())) {
                // This might theoretically happen when a lot of brackets get cleaned up
                // after changing the column of the first bracket we see
                continue;
            }

            BracketItem *bi = score->resolve(score_brackets[i]);
            if (!bi || bi->column() > level) {
                continue;
            }

            if (bi->bracket_type() == BracketType::NO_BRACKET || bi->bracket_type() == BracketType::GROUP) {
                continue;
            }

            bi->change_property(Pid::BRACKET_COLUMN, bi->column() + 1);
        }
    }

    mutate_staff_brackets(staff, level, type, span, true);
}

void EditStaffBrackets::fill_brackets(Score *score, staff_idx_t staff_idx, loia::usize idx) {
    // make sure index idx is valid
    loia::Vec<BracketItemId> &staff_brackets = score->mut_bracket_ids(staff_idx);
    for (loia::usize i = staff_brackets.size(); i <= idx; ++i) {
        auto bi = OwnedPtr<BracketItem>(Factory::create_bracket_item(score->dummy()));
        bi->set_start_staff_idx(staff_idx);
        bi->set_column(i);
        bi->set_score(score);
        staff_brackets.push_back(EngravingObject::dom_handle(bi.release()));
    }
}

void EditStaffBrackets::clean_brackets(Score *score, staff_idx_t staff_idx) {
    // remove NO_BRACKET entries from the end of list
    loia::Vec<BracketItemId> &staff_brackets = score->mut_bracket_ids(staff_idx);
    while (!staff_brackets.empty()) {
        BracketItem *bi = score->resolve(staff_brackets.back());
        if (bi && bi->bracket_type() != BracketType::NO_BRACKET) {
            break;
        }
        staff_brackets.pop_back();
        delete bi;
    }
}

void EditStaffBrackets::adjust_brackets_del(Score *score, loia::usize sidx, loia::usize eidx) {
    IF_ASSERT_FAILED(sidx < eidx && eidx <= score->staves().size()) { return; }

    for (loia::usize staff_idx = 0; staff_idx < eidx; ++staff_idx) {
        const loia::Vec<BracketItem *> staff_brackets = score->brackets(staff_idx).to_vec();
        for (BracketItem *bi : staff_brackets) {
            loia::usize span = bi->bracket_span();
            if ((span == 0) || ((staff_idx + span) <= sidx)) {
                continue;
            }
            const bool starts_outside_deleted_range = (staff_idx < sidx);
            const bool ends_outside_deleted_range = ((staff_idx + span) >= eidx);
            if (starts_outside_deleted_range && ends_outside_deleted_range) {
                // Shorten the bracket by the number of staves deleted
                bi->change_property(Pid::BRACKET_SPAN, int(span - (eidx - sidx)));
            } else if (starts_outside_deleted_range) {
                // Shorten the bracket by the number of staves deleted that were spanned by it
                bi->change_property(Pid::BRACKET_SPAN, int(sidx - staff_idx));
            } else if (ends_outside_deleted_range) {
                const loia::usize column = bi->column();
                const BracketType bracket_type = bi->bracket_type();
                mutate_staff_brackets(score->staves()[staff_idx], bi->column(), BracketType::NO_BRACKET, 0, false);
                int new_span = int(span - (eidx - staff_idx));
                if (eidx < score->staves().size() && new_span > 0) {
                    // Move the bracket past the end of the deleted range,
                    // and shorten it by the number of staves deleted that were spanned by it.

                    EditStaffBrackets::add_bracket_tracked(score, score->staves()[eidx], column, bracket_type, new_span);
                }
            }
        }
    }
}

void EditStaffBrackets::set_bracket_type(Score *score, staff_idx_t staff_idx, loia::usize idx, BracketType val) {
    fill_brackets(score, staff_idx, idx);
    auto *bracket = score->brackets(staff_idx)[idx];
    if (val == BracketType::NO_BRACKET) source_child_removed(*score, bracket);
    bracket->set_bracket_type(val);
    if (val != BracketType::NO_BRACKET) source_child_added(*score, bracket);
    clean_brackets(score, staff_idx);
}

void EditStaffBrackets::change_bracket_column(Score *score, staff_idx_t staff_idx, loia::usize old_column, loia::usize new_column) {
    if (old_column == new_column) {
        return;
    }

    loia::usize idx = loia::max(old_column, new_column);
    fill_brackets(score, staff_idx, idx);
    loia::Vec<BracketItemId> &staff_brackets = score->mut_bracket_ids(staff_idx);
    int step = new_column > old_column ? 1 : -1;
    for (loia::usize i = old_column; i != new_column; i += step) {
        loia::usize old_idx = i;
        loia::usize new_idx = i + step;
        score->resolve(staff_brackets[old_idx])->set_column(new_idx);
        score->resolve(staff_brackets[new_idx])->set_column(old_idx);
        engrave::base::swap_items_at(staff_brackets, old_idx, new_idx);
    }
    clean_brackets(score, staff_idx);
}

void EditStaffBrackets::set_bracket_span(Score *score, staff_idx_t staff_idx, loia::usize idx, loia::usize val) {
    fill_brackets(score, staff_idx, idx);
    score->brackets(staff_idx)[idx]->set_bracket_span(val);
}

void EditStaffBrackets::set_bracket_visible(Score *score, staff_idx_t staff_idx, loia::usize idx, bool v) {
    fill_brackets(score, staff_idx, idx);
    score->brackets(staff_idx)[idx]->set_visible(v);
}

void EditStaffBrackets::add_bracket(Score *score, staff_idx_t staff_idx, BracketItem *b) {
    LOIA_DEBUG_ASSERT(b && !b->dom_id().is_null());
    loia::Vec<BracketItemId> &staff_brackets = score->mut_bracket_ids(staff_idx);
    b->set_start_staff_idx(staff_idx);
    if (!staff_brackets.empty() && score->resolve(staff_brackets[0])->bracket_type() == BracketType::NO_BRACKET) {
        delete score->resolve(staff_brackets[0]);
        staff_brackets[0] = EngravingObject::dom_handle(b);
    } else {
        //
        // create new bracket level
        //
        for (staff_idx_t sidx = 0; sidx < score->nstaves(); ++sidx) {
            if (sidx == staff_idx) {
                score->mut_bracket_ids(staff_idx).push_back(EngravingObject::dom_handle(b));
                b->set_score(score);
            } else {
                BracketItem *bi = Factory::create_bracket_item(score->dummy());
                bi->set_start_staff_idx(sidx);
                bi->set_score(score);
                score->mut_bracket_ids(sidx).push_back(EngravingObject::dom_handle(bi));
            }
        }
    }
    source_child_added(*score, b);
}

void EditStaffBrackets::insert_bracket(Score *score, staff_idx_t staff_idx, BracketItem *b) {
    LOIA_DEBUG_ASSERT(b && !b->dom_id().is_null());
    b->set_start_staff_idx(staff_idx);
    loia::usize column = b->column();
    loia::Vec<BracketItemId> &staff_brackets = score->mut_bracket_ids(staff_idx);
    if (column < staff_brackets.size()) {
        if (BracketItem *old = score->resolve(staff_brackets[column])) {
            delete old;
        }
        staff_brackets[column] = EngravingObject::dom_handle(b);
    } else if (column == staff_brackets.size()) {
        staff_brackets.push_back(EngravingObject::dom_handle(b));
    } else {
        fill_brackets(score, staff_idx, column - 1);
        score->mut_bracket_ids(staff_idx).push_back(EngravingObject::dom_handle(b));
    }
    source_child_added(*score, b);
}
