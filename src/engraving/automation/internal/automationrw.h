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
#pragma once

#include <loia/expected.h>
#include <loia/span.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/vec.h>

namespace mu::engraving {
struct AutomationData;

struct AutomationRW {
    static void read(AutomationData &data, loia::Span<const loia::u8> json);
    static loia::Expected<loia::Vec<loia::u8>, loia::String> write(const AutomationData &data, bool write_generated);
};
} // namespace mu::engraving
