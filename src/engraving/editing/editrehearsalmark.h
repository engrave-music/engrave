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

#pragma once

#include <loia/string.h>

namespace mu::engraving {
struct RehearsalMark;
struct Score;
struct Transaction;

struct EditRehearsalMark {

    static loia::String create_rehearsal_mark_text(const Score *score, RehearsalMark *current);

    // Finds next rehearsal mark in the sequence established by previous.
    static loia::String next_rehearsal_mark_text(const RehearsalMark *previous, const RehearsalMark *current);
};
} // namespace mu::engraving
