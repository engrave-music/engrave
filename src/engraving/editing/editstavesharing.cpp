/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited and others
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

#include "editstavesharing.h"

#include "dom/factory.h"
#include "dom/instrtemplate.h"
#include "dom/part.h"
#include "dom/score.h"
#include "dom/sharedpart.h"
#include "dom/staff.h"
#include "engraving/editing/cmd.h"
#include "mutationsession.h"

using namespace mu::engraving;

void EditStaveSharing::disconnect_shared_part(SharedPart *shared_part, Part *origin_part) {
    Score *score = origin_part->score();
    mutate_shared_origin(shared_part, origin_part, false);
    score->remove_staff_tracked(shared_part->staves().back());
}

void EditStaveSharing::handle_remove_part(Part *part) {
    Score *score = part->score();

    if (SharedPart *shared_part = part->shared_part()) {
        disconnect_shared_part(shared_part, part);
        if (shared_part->origin_parts().empty()) {
            score->cmd_remove_part(shared_part);
        }
    } else if (part->is_shared_part()) {
        shared_part = to_shared_part(part);
        loia::Vec<Part *> origin_parts = shared_part->origin_parts();
        for (Part *origin_part : origin_parts) {
            mutate_shared_origin(shared_part, origin_part, false);
        }
    }
}
