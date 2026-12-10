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

#include "logstream.h" // IWYU pragma: export

namespace muse::logger {
enum class Level { Off, Normal, Debug, Full };

bool enabled(Level level);

struct LogInput {
    explicit LogInput(loia::StrView type);
    ~LogInput();
    LogInput(const LogInput &) = delete;
    LogInput &operator=(const LogInput &) = delete;

    inline Stream &stream() { return stream_; }

    Stream &stream(const char *format, ...);

private:
    loia::StrView type_;
    Stream stream_;
};

struct Logger {
    static Logger *instance();
    void setLevel(Level);
};
} // namespace muse::logger
