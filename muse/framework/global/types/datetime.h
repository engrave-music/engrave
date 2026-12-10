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

#include <loia/str_view.h>
#include <loia/string.h>

namespace muse {
enum class DateFormat {
    ISO_DATE,
};

struct Date {
    Date() = default;

    inline Date(int y, int m, int d) : year_(y), month_(m), day_(d) {}

    static Date current_date();

    loia::String to_string(DateFormat format = DateFormat::ISO_DATE) const;
    static Date from_string_iso_format(loia::StrView str);

private:
    int year_ = 0;
    int month_ = 0;
    int day_ = 0;
};
} // namespace muse
