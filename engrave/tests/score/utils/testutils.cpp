/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2024 MuseScore Limited and others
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

module;

#include <loia/macros/test.h>

module engrave.score.test_utils;

import loia;
import loia.test;
import engrave.score.dom;

using namespace engrave::score;

Score *TestUtils::create_part(MasterScore *master_score, loia::usize part_number) {
    loia::Vec<Part *> parts;
    parts.push_back(master_score->parts()[part_number]);
    auto part_owner = master_score->create_score();
    Score *nscore = part_owner.get();
    CHECK(nscore, "nscore is null");
    if (!nscore) {
        return nullptr;
    }

    Excerpt *ex = new Excerpt(master_score);
    ex->set_excerpt_score(loia::move(part_owner));
    ex->set_parts(parts);
    ex->set_name(parts.front()->part_name());
    Excerpt::create_excerpt(ex);

    master_score->excerpts().push_back(ex);
    master_score->set_excerpts_changed(true);

    return nscore;
}

Score *TestUtils::create_empty_part(MasterScore *master_score) {
    auto part_owner = master_score->create_score();
    Score *nscore = part_owner.get();
    CHECK(nscore, "nscore is null");
    if (!nscore) {
        return nullptr;
    }

    Excerpt *ex = new Excerpt(master_score);
    ex->set_excerpt_score(loia::move(part_owner));

    Excerpt::create_excerpt(ex);

    master_score->excerpts().push_back(ex);
    master_score->set_excerpts_changed(true);

    return nscore;
}

void TestUtils::create_parts(MasterScore *master_score, loia::usize number_of_parts) {
    CHECK(number_of_parts > 0);

    for (loia::usize part = 0; part < number_of_parts; part++) {
        create_part(master_score, part);
    }
}
