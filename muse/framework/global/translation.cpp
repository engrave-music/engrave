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
#include "translation.h"

#include "log.h"
#include "types/text_ops.h"

using namespace muse;

static loia::String translate([[maybe_unused]] const char *context, const char *key, [[maybe_unused]] const char *disambiguation,
                              [[maybe_unused]] int n) {
    return text_ops::from_utf8(key);
}

loia::String muse::trc(const char *context, const char *key, const char *disambiguation, int n) {
    return translate(context, key, disambiguation, n);
}

loia::String muse::mtrc(const char *context, const char *key, const char *disambiguation, int n) {
    return translate(context, key, disambiguation, n);
}

loia::String muse::mtrc(const char *context, const loia::String &key, const char *disambiguation, int n) {
    return translate(context, key.c_str(), disambiguation, n);
}

loia::String muse::mtrc(const char *context, const loia::String &key, const loia::String &disambiguation, int n) {
    return translate(context, key.c_str(), disambiguation.empty() ? nullptr : disambiguation.c_str(), n);
}
