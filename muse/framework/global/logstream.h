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
#include <loia/traits.h>

namespace muse::logger {
struct Stream {
    Stream() = default;
    ~Stream() = default;
    Stream(const Stream &) = delete;
    Stream &operator=(const Stream &) = delete;

    Stream &operator<<(bool);
    Stream &operator<<(char);
    Stream &operator<<(short);
    Stream &operator<<(unsigned short);
    Stream &operator<<(char16_t);
    Stream &operator<<(char32_t);
    Stream &operator<<(int);
    Stream &operator<<(unsigned int);
    Stream &operator<<(long);
    Stream &operator<<(unsigned long);
    Stream &operator<<(long long);
    Stream &operator<<(unsigned long long);
    Stream &operator<<(float);
    Stream &operator<<(double);
    Stream &operator<<(const void *);
    Stream &operator<<(const char *);
    Stream &operator<<(loia::StrView);

    // Exact match for byte strings (std::string, loia::String): a StrView conversion would be
    // ambiguous with the implicit std::string constructors of io::PathT and AsciiStringView.
    template <class S>
        requires requires(const S &s) {
            { s.data() } -> loia::SameAs<const char *>;
            { s.size() } -> loia::Integral;
        }
    Stream &operator<<(const S &text) {
        return *this << loia::StrView(text.data(), static_cast<loia::usize>(text.size()));
    }

    const loia::String &str() const noexcept { return buf_; }

private:
    loia::String buf_;
};
} // namespace muse::logger
