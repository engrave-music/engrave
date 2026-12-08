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
#include "datetime.h"

#include <assert.h>
#include <stdio.h>
#include <time.h>

#include <loia/algo.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/time.h>
#include <loia/types.h>

#include "text_ops.h"

namespace muse {
namespace {
bool parse_digits(loia::StrView &sv, loia::usize max_digits, int &out) {
    if (sv.empty() || sv.front() < '0' || sv.front() > '9') {
        return false;
    }
    int value = 0;
    loia::usize count = 0;
    while (count < max_digits && !sv.empty() && sv.front() >= '0' && sv.front() <= '9') {
        value = value * 10 + (sv.front() - '0');
        sv.remove_prefix(1);
        ++count;
    }
    out = value;
    return true;
}

bool consume_char(loia::StrView &sv, char expected) {
    if (sv.empty() || sv.front() != expected) {
        return false;
    }
    sv.remove_prefix(1);
    return true;
}
} // namespace

Date Date::current_date() {
    const time_t sec = static_cast<time_t>(loia::SystemClock::now().since_unix_epoch().as_ns() / 1'000'000'000LL);
    tm tm{};
#ifdef _WIN32
    const bool ok = localtime_s(&tm, &sec) == 0;
#else
    const bool ok = localtime_r(&sec, &tm) != nullptr;
#endif
    assert(ok);
    if (!ok) {
        return {};
    }
    return Date(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);
}

loia::String Date::to_string(DateFormat) const {
    char buf[48];
    const int n = snprintf(buf, sizeof(buf), "%04d-%02d-%02d", loia::max(year_, 1900), loia::max(month_, 1), loia::max(day_, 1));
    return n > 0 && static_cast<loia::usize>(n) < sizeof(buf) ? text_ops::from_ascii(buf, static_cast<loia::usize>(n)) : loia::String();
}

Date Date::from_string_iso_format(loia::StrView sv) {
    while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t' || sv.front() == '\r' || sv.front() == '\n')) {
        sv.remove_prefix(1);
    }

    int year = 1900;
    int month = 1;
    int day = 0;
    int parsed = 0;
    if (parse_digits(sv, 4, parsed)) {
        year = parsed;
        if (consume_char(sv, '-') && parse_digits(sv, 2, parsed) && parsed >= 1 && parsed <= 12) {
            month = parsed;
            if (consume_char(sv, '-') && parse_digits(sv, 2, parsed) && parsed >= 1 && parsed <= 31) {
                day = parsed;
            }
        }
    }
    return Date(year, month, day);
}
} // namespace muse
