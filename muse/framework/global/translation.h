/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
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

#include <loia/string.h>

namespace muse {
loia::String trc(const char *context, const char *key, const char *disambiguation = nullptr, int n = -1);

loia::String mtrc(const char *context, const char *key, const char *disambiguation = nullptr, int n = -1);
loia::String mtrc(const char *context, const loia::String &key, const char *disambiguation = nullptr, int n = -1);
loia::String mtrc(const char *context, const loia::String &key, const loia::String &disambiguation, int n = -1);

} // namespace muse

#define MUSE_TRANSLATE_NOOP(ctx, msg) msg
